// @spec feature: PR 差分の一時レビュー（ephemeral PR diff review）
#include "review/dual_layer_gate.hpp"

#include "domains/authoring/types.hpp"
#include "domains/program/config.hpp"
#include "domains/program/deps.hpp"
#include "domains/program/derive.hpp"
#include "domains/program/diagnose.hpp"
#include "frameworks/scan_text.hpp"
#include "knowledge/base/identity.hpp"
#include "modules/types.hpp"
#include "review/locator.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace anatomia::review {
namespace {
using Clause = BusinessDomainGate::Clause;

std::string normalized(std::string_view path) {
    std::string result{path};
    std::ranges::replace(result, '\\', '/');
    if (result.starts_with("./")) result.erase(0, 2);
    return result;
}

void decide(DualLayerGateResult& gate, DualLayerGateMode mode, std::size_t violations) {
    gate.mode = mode;
    gate.would_block = violations > 0;
    gate.pass = !gate.would_block;
    gate.blocking = mode == DualLayerGateMode::Enforced && gate.would_block;
}

bool is_owned(const SpecClause& clause, std::span<const domains::EditableDomainDef> domains) {
    const auto located = clause.source_file + ":" + clause.heading;
    return std::ranges::any_of(domains, [&](const auto& domain) {
        return domain.spec_refs &&
               std::ranges::any_of(*domain.spec_refs, [&](const auto& reference) {
                   return reference == clause.id || reference == clause.heading ||
                          reference == located;
               });
    });
}

Unexpected<ReviewFailure> failed(std::string message) {
    return Unexpected{ReviewFailure{ReviewError::Analysis, std::move(message)}};
}

// The same inventory as `domains program`, so its unclassified count and this gate agree.
ReviewResult<std::set<std::string>> unclassified_symbols(const DualLayerInputView& input) {
    const auto config = domains::load_program_domain_config(input.repo_path);
    if (!config) return failed(config.error().message);
    const auto inventory = domains::build_program_domain_inputs(input.repo_path, input.functions);
    const auto project = knowledge::normalize_id_segment(
        frameworks::scan::path::basename(input.repo_path), "project");
    if (!project) return failed(std::string{knowledge::to_string(project.error())});
    const auto graph = domains::derive_program_domains({.project_id = *project,
                                                        .source_revision = input.source_revision,
                                                        .modules = inventory.modules,
                                                        .symbols = inventory.symbols,
                                                        .config = *config});
    if (!graph) return failed(graph.error().message);
    std::set<std::string> result;
    for (const auto& diagnostic : graph->diagnostics)
        result.insert(diagnostic.symbol_ids.begin(), diagnostic.symbol_ids.end());
    return result;
}

// Changed clauses which no domain refers to. A dependency update needs no owner.
std::vector<Clause> unowned_clauses(const DualLayerInputView& input) {
    std::set<std::string> changed;
    for (const auto& path : input.changed_paths) changed.insert(normalized(path));
    std::vector<Clause> result;
    for (const auto& clause : input.spec_clauses)
        if (changed.contains(normalized(clause.source_file)) &&
            !is_owned(clause, input.business_domains))
            result.push_back({clause.id, clause.source_file, clause.heading});
    std::ranges::stable_sort(result, [](const auto& a, const auto& b) {
        return frameworks::scan::compare(a.id, b.id) < 0;
    });
    return result;
}
} // namespace

ReviewResult<DualLayerReview> build_dual_layer_review(const DualLayerInputView& input) {
    const auto unclassified = unclassified_symbols(input);
    if (!unclassified) return Unexpected{unclassified.error()};
    DualLayerReview review;
    auto& program = review.program;
    for (const auto& anchor : input.changed_anchors) {
        if (unclassified->contains(anchor)) program.unclassified_anchors.push_back(anchor);
        // Missing business ownership of code is information, never a violation.
        if (!input.business_owned_anchors.has(anchor))
            program.business_unowned_anchors.push_back(anchor);
    }
    detail::sort_text(program.unclassified_anchors);
    detail::sort_text(program.business_unowned_anchors);
    decide(program, input.mode, program.unclassified_anchors.size());

    auto& business = review.business;
    business.skipped_for_dependency_only_change =
        !input.changed_paths.empty() &&
        std::ranges::all_of(input.changed_paths, [](const auto& path) {
            return domains::is_dependency_artifact_path(path);
        });
    if (!business.skipped_for_dependency_only_change)
        business.unowned_clauses = unowned_clauses(input);
    decide(business, input.mode, business.unowned_clauses.size());
    return review;
}
} // namespace anatomia::review
