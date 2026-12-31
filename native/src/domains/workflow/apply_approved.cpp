#include "domains/workflow/apply_approved.hpp"

#include "domains/core/assignment.hpp"
#include "domains/discovery/investigate_orphans.hpp"
#include "domains/workflow/file_rollback.hpp"
#include "domains/workflow/keyed_mutex.hpp"
#include "domains/workflow/support.hpp"

#include <map>
#include <set>

namespace anatomia::domains {
namespace {
using workflow::authored;
using workflow::Definitions;
using workflow::failure;
using workflow::Names;
using Proposal = ApprovedOrphanDomainProposal;
using Applied = ApprovedOrphanApplyResult;
using Approved = ApprovedOrphanGateApplyResult;
using Conflict = OrphanApprovalConflictError;
using Dimension = Conflict::Dimension;

WorkflowResult<Names> paths_for(std::string_view repo, std::string_view dir,
                                std::span<const Proposal> proposals) {
    Names paths;
    for (const auto& item : proposals) {
        const auto file = authored(domain_file_name(item.domain.name));
        if (!file) return Unexpected{file.error()};
        paths.push_back(workflow::join(dir, *file));
    }
    for (const auto& item : proposals) {
        const auto spec = approved_domain_spec_relative_path(item.domain.name);
        if (!spec) return Unexpected{spec.error()};
        paths.push_back(workflow::join(repo, *spec));
    }
    return paths;
}
WorkflowResult<std::monostate> check_names(const Definitions& existing,
                                           std::span<const Proposal> proposals) {
    std::set<std::string> names, paths;
    for (const auto& item : existing) {
        const auto& name = item.definition->name;
        names.insert(name);
        const auto file = authored(domain_file_name(name));
        if (!file) return Unexpected{file.error()};
        paths.insert(*file);
    }
    for (const auto& proposal : proposals) {
        const auto& name = proposal.domain.name;
        if (names.contains(name))
            return failure("domain \"" + name +
                           "\" already exists; merge or rename the proposal explicitly");
        const auto file = authored(domain_file_name(name));
        if (!file) return Unexpected{file.error()};
        if (!paths.insert(*file).second)
            return failure("domain \"" + name + "\" collides with ontology file \"" + *file +
                           "\"; rename it explicitly");
    }
    return std::monostate{};
}
Names anchors(std::span<const discovery::OrphanFunctionLocation> locations) {
    Names result;
    for (const auto& fn : locations) result.push_back(fn.anchor.value);
    std::ranges::sort(result, lapilli::text::JsLess{});
    return result;
}
Unexpected<WorkflowFailure> conflict(Dimension dimension, const std::string& expected,
                                     const std::string& current) {
    const std::string label = dimension == Dimension::Analysis ? "analysis" : "spec";
    return workflow::reject(
        Conflict{{"stale_orphan_proposal: " + label + " snapshot changed; expected " + expected +
                  ", current " + current},
                 dimension,
                 expected,
                 current});
}
WorkflowResult<std::vector<Proposal>> checked_proposals(
    const ApproveOrphanDomainInput& input, const CurrentOrphanApprovalEvidence& current) {
    if (current.analysis_snapshot_id != input.analysis_snapshot_id)
        return conflict(Dimension::Analysis, input.analysis_snapshot_id,
                        current.analysis_snapshot_id);
    std::map<std::string, const discovery::OrphanFeatureGroup*> groups;
    for (const auto& group : current.candidate_groups) groups[group.group_id] = &group;
    std::set<std::string> ids, names;
    std::vector<Proposal> trusted;
    for (const auto& item : input.proposals) {
        if (item.snapshot_id != current.analysis_snapshot_id)
            return conflict(Dimension::Analysis, item.snapshot_id, current.analysis_snapshot_id);
        if (item.spec_snapshot_id != current.spec_snapshot_id)
            return conflict(Dimension::Spec, item.spec_snapshot_id, current.spec_snapshot_id);
        const auto found = groups.find(item.group_id);
        if (found == groups.end())
            return failure("unknown or non-candidate orphan group \"" + item.group_id + "\"");
        if (!ids.insert(item.group_id).second)
            return failure("duplicate approved orphan group \"" + item.group_id + "\"");
        const auto& evidence = found->second->functions;
        if (anchors(item.evidence) != anchors(evidence))
            return failure("proposal " + item.proposal_id +
                           " evidence does not match its orphan group");
        if (!names.insert(item.domain.name).second)
            return failure("duplicate approved domain name \"" + item.domain.name + "\"");
        trusted.push_back(item);
        trusted.back().evidence = evidence;
    }
    return trusted;
}
} // namespace

WorkflowResult<EditableDomainDef> orphan_proposal_to_editable_def(
    const ApprovedOrphanDomainProposal& proposal) {
    const auto& draft = proposal.domain;
    const auto valid = assert_domain_definition_name(draft.name);
    if (!valid) return failure(valid.error().message);
    auto def = std::make_shared<DomainDef>();
    def->name = draft.name;
    def->description = draft.description;
    def->membership.emplace();
    // The approved record names its members ahead of the empty rule lists.
    Json members = Json::array();
    for (const auto& fn : proposal.evidence) {
        auto path = fn.file;
        std::ranges::replace(path, '\\', '/');
        NodeFilter filter;
        filter.path_pattern = "(^|/)" + workflow::escaped(path) + "$";
        filter.name_pattern = "^" + workflow::escaped(fn.name) + "$";
        filter.signature_shape_pattern = "^" + workflow::escaped(fn.signature_shape) + "$";
        members.push_back({{"pathPattern", *filter.path_pattern},
                           {"namePattern", *filter.name_pattern},
                           {"signatureShapePattern", *filter.signature_shape_pattern}});
        def->membership->push_back(std::move(filter));
    }
    def->source_definition = Json{{"name", draft.name},
                                  {"description", draft.description},
                                  {"membership", std::move(members)}};
    def->card_template = "Summarise the \"" + draft.name + "\" domain: " + draft.description;
    const auto path = approved_domain_spec_relative_path(draft.name);
    if (!path) return Unexpected{path.error()};
    std::set<std::string, lapilli::text::JsLess> refs(draft.spec_refs.begin(),
                                                      draft.spec_refs.end());
    refs.insert(*path);
    refs.insert(proposal.spec.title);
    EditableDomainDef result{std::move(def),
                             DomainSource::Manual,
                             {},
                             draft.mechanics,
                             Names(refs.begin(), refs.end()),
                             draft.rationale,
                             {}};
    result.locked_fields.emplace().emplace_back(AllFields{});
    return result;
}
WorkflowResult<ApprovedOrphanApplyResult> apply_approved_orphan_domains(
    std::string_view root, std::string_view dir, std::span<const Proposal> proposals) noexcept {
    try {
        const auto existing = authored(load_editable_domains(dir));
        if (!existing) return Unexpected{existing.error()};
        const auto status = check_names(*existing, proposals);
        if (!status) return Unexpected{status.error()};
        Applied applied;
        for (const auto& item : proposals) {
            auto definition = orphan_proposal_to_editable_def(item);
            if (!definition) return Unexpected{definition.error()};
            applied.definitions.push_back(std::move(*definition));
        }
        const auto paths = paths_for(root, dir, proposals);
        if (!paths) return Unexpected{paths.error()};
        return with_file_rollback<Applied>(*paths, [&]() -> WorkflowResult<Applied> {
            auto written = save_approved_domain_specs(root, proposals);
            if (!written) return Unexpected{written.error()};
            applied.written_specs = std::move(*written);
            for (const auto& definition : applied.definitions) {
                auto file = authored(save_editable_domain(dir, definition));
                if (!file) return Unexpected{file.error()};
                applied.written_domains.push_back(std::move(*file));
            }
            return std::move(applied);
        });
    } catch (const std::exception& error) {
        return failure(error.what(), WorkflowError::Io);
    }
}
WorkflowResult<ApprovedOrphanGateApplyResult> approve_and_apply_orphan_domains(
    const ApproveOrphanDomainInput& input, const GateBApprovalPersistence* persistence) noexcept {
    return with_domain_workflow_lock<Approved>(
        input.repo_root, input.ontology_dir, [&]() -> WorkflowResult<Approved> {
            const auto gate = require_gate_a_approval(input.repo_root, input.ontology_dir);
            if (!gate) return Unexpected{gate.error()};
            const auto evidence = input.load_current_evidence();
            if (!evidence) return Unexpected{evidence.error()};
            const auto trusted = checked_proposals(input, *evidence);
            if (!trusted) return Unexpected{trusted.error()};
            auto targets = paths_for(input.repo_root, input.ontology_dir, *trusted);
            if (!targets) return Unexpected{targets.error()};
            targets->push_back(domain_discovery_gate_path(input.repo_root));
            return with_file_rollback<Approved>(*targets, [&]() -> WorkflowResult<Approved> {
                auto written =
                    apply_approved_orphan_domains(input.repo_root, input.ontology_dir, *trusted);
                if (!written) return Unexpected{written.error()};
                const auto loaded = authored(load_editable_domains(input.ontology_dir));
                if (!loaded) return Unexpected{loaded.error()};
                const auto saver = persistence ? persistence->save_approval : save_gate_a_approval;
                auto refreshed = saver(input.repo_root, gate->baseline_snapshot_id, *loaded);
                if (!refreshed) return Unexpected{refreshed.error()};
                return Approved{std::move(*written), std::move(*refreshed)};
            });
        });
}
} // namespace anatomia::domains
