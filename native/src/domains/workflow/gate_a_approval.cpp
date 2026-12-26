#include "domains/workflow/gate_a_approval.hpp"

#include "domains/authoring/reconcile.hpp"
#include "domains/workflow/file_rollback.hpp"
#include "domains/workflow/keyed_mutex.hpp"
#include "domains/workflow/support.hpp"

#include <map>
#include <set>

namespace anatomia::domains {
namespace {
using Input = ApplyGateAApprovalInput;
using Result = ApplyGateAApprovalResult;
using Persistence = GateAApprovalPersistence;
using workflow::Definitions;
using workflow::failure;
using workflow::Names;
using Set = std::set<std::string>;
using Prior = std::map<std::string, EditableDomainDef>;
Persistence defaults() {
    return {
        [](auto dir) { return workflow::authored(load_editable_domains(dir)); },
        [](auto dir) { return workflow::authored(editable_domain_document_paths(dir)); },
        [](auto dir, auto items) { return workflow::authored(save_editable_domains(dir, items)); },
        save_gate_a_approval};
}
bool differs(const EditableDomainDef& before, const EditableDomainDef& after) {
    const auto a = authoring::editable_json(before);
    const auto b = authoring::editable_json(after);
    const auto changed = [&](std::string_view key) {
        return a.contains(key) != b.contains(key) ||
               (a.contains(key) &&
                lapilli::json::stringify(a.at(key)) != lapilli::json::stringify(b.at(key)));
    };
    return std::ranges::any_of(authoring::kFieldNames, changed) || changed("mechanics") ||
           changed("specRefs") || changed("rationale");
}
WorkflowResult<Prior> validate(const Input& input, const Definitions& existing,
                               const Set& overrides) {
    Prior prior;
    for (const auto& def : existing) {
        if (!def.definition) return failure("missing definition");
        const auto& name = def.definition->name;
        if (!prior.emplace(name, def).second)
            return failure("duplicate existing domain \"" + name + "\"");
    }
    Set names;
    for (const auto& draft : input.drafts) {
        if (workflow::blank(draft.name)) return failure("draft.name is required");
        if (!names.insert(draft.name).second)
            return failure("duplicate domain draft \"" + draft.name + "\"");
    }
    if (input.override_names)
        for (const auto& name : *input.override_names) {
            if (workflow::blank(name)) return failure("overrideNames entry is required");
            if (!prior.contains(name) || !names.contains(name))
                return failure("override domain \"" + name +
                               "\" must identify an existing domain with a submitted draft");
        }
    Names missing;
    for (const auto& draft : input.drafts) {
        const auto found = prior.find(draft.name);
        if (found == prior.end()) continue;
        const auto& old = found->second;
        if (old.source != DomainSource::Manual &&
            (!old.locked_fields || old.locked_fields->empty()))
            continue;
        const auto next = workflow::authored(draft_to_editable_def(draft));
        if (!next) return Unexpected{next.error()};
        if (differs(old, *next) && !overrides.contains(draft.name)) missing.push_back(draft.name);
    }
    if (!missing.empty())
        return workflow::reject(GateAOverrideRequiredError{
            {"explicit_domain_override_required: " + workflow::joined(missing, ", ")}, missing});
    return prior;
}
WorkflowResult<ReconcileResult> reconcile(const Input& input, Definitions existing,
                                          const Set& overrides) {
    const auto prior = validate(input, existing, overrides);
    if (!prior) return Unexpected{prior.error()};
    for (auto& definition : existing)
        if (overrides.contains(definition.definition->name)) {
            definition.source = DomainSource::Reconstructed;
            definition.locked_fields.emplace();
        }
    auto result = workflow::authored(reconcile_drafts(existing, input.drafts));
    if (!result) return Unexpected{result.error()};
    result->updated.clear();
    result->preserved.clear();
    for (const auto& draft : input.drafts) {
        if (!prior->contains(draft.name)) continue;
        const auto& rows = result->merged;
        const auto item = std::ranges::find_if(
            rows, [&](const auto& row) { return row.definition->name == draft.name; });
        if (item == rows.end()) return failure("reconcile omitted domain \"" + draft.name + "\"");
        (differs(prior->at(draft.name), *item) ? result->updated : result->preserved)
            .push_back(draft.name);
    }
    for (auto& row : result->merged) {
        row.source = DomainSource::Manual;
        row.locked_fields.emplace().emplace_back(AllFields{});
    }
    return result;
}
GateAReconcileSummary summary(const ReconcileResult& result, const Set& overrides) {
    GateAReconcileSummary out{result.added, result.updated,      result.added, result.preserved,
                              {},           result.merged.size()};
    for (const auto& name : result.updated)
        (overrides.contains(name) ? out.overridden : out.accepted).push_back(name);
    return out;
}
WorkflowResult<Result> apply(const Input& input, const Persistence& io) {
    auto existing = io.load_definitions(input.ontology_dir);
    if (!existing) return Unexpected{existing.error()};
    const auto actual = input.compute_snapshot(*existing);
    if (!actual) return Unexpected{actual.error()};
    if (workflow::blank(*actual)) return failure("computed snapshotId is required");
    if (*actual != input.expected_snapshot_id)
        return workflow::reject(
            GateAApprovalConflictError{{"stale_domain_proposal: the spec, code, or domains changed "
                                        "after proposal generation; create a fresh proposal"},
                                       input.expected_snapshot_id,
                                       *actual});
    Set overrides;
    if (input.override_names)
        overrides.insert(input.override_names->begin(), input.override_names->end());
    const auto resolved = reconcile(input, std::move(*existing), overrides);
    if (!resolved) return Unexpected{resolved.error()};
    const auto& definitions = resolved->merged;
    WorkflowResult<Names> documents = Names{};
    if (io.list_definition_paths) documents = io.list_definition_paths(input.ontology_dir);
    if (!documents) return Unexpected{documents.error()};
    const auto paths =
        workflow::targets(input.repo_root, input.ontology_dir, definitions, std::move(*documents));
    if (!paths) return Unexpected{paths.error()};
    return with_file_rollback<Result>(*paths, [&]() -> WorkflowResult<Result> {
        auto written = io.save_definitions(input.ontology_dir, definitions);
        if (!written) return Unexpected{written.error()};
        auto gate = io.save_approval(input.repo_root, *actual, definitions);
        if (!gate) return Unexpected{gate.error()};
        return Result{*actual,          definitions,
                      *resolved,        summary(*resolved, overrides),
                      std::move(*gate), std::move(*written)};
    });
}
} // namespace
WorkflowResult<ApplyGateAApprovalResult> apply_gate_a_approval(
    const ApplyGateAApprovalInput& input, const GateAApprovalPersistence* persistence) noexcept {
    if (workflow::blank(input.repo_root)) return failure("repoRoot is required");
    if (workflow::blank(input.ontology_dir)) return failure("ontologyDir is required");
    if (workflow::blank(input.expected_snapshot_id))
        return failure("expectedSnapshotId is required");
    return with_domain_workflow_lock<Result>(input.repo_root, input.ontology_dir, [&] {
        return apply(input, persistence ? *persistence : defaults());
    });
}
} // namespace anatomia::domains
