#include "web_cache/program_domain_view.hpp"

#include "common/js/node_path.hpp"
#include "core/analyze.hpp"
#include "domains/program/config.hpp"
#include "domains/program/derive.hpp"
#include "domains/program/layer_policy.hpp"
#include "frameworks/scan_text.hpp"
#include "knowledge/base/identity.hpp"
#include "knowledge/types.hpp"
#include "review/build.hpp"
#include "web/export/document.hpp"
#include "web_cache/refactoring_signals.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace anatomia::web_cache {
namespace {
#ifdef _WIN32
namespace paths = node_path::win32;
#else
namespace paths = node_path::posix;
#endif
using frameworks::scan::compare;
using Text = std::unordered_map<std::string, std::string>;
constexpr std::array<std::string_view, 6> kClassEdges{"implements", "overrides", "depends",
                                                      "calls",      "reads",     "writes"};

std::size_t weight_of(const web::VisEdge& edge) { return edge.member_edge_count.value_or(1); }

// The value for the key, or an empty text for a key without one.
const std::string& look_up(const Text& map, const std::string& key) {
    static const std::string none;
    const auto found = map.find(key);
    return found == map.end() ? none : found->second;
}

// A key of parts that cannot hold a NUL.
std::string joined(std::initializer_list<std::string_view> parts) {
    std::string key;
    for (const auto part : parts) key.append(part).push_back('\0');
    key.pop_back();
    return key;
}

struct DomainModuleEdge {
    std::string from_domain;
    std::string to_domain;
    ModuleDependency link;
};
struct DomainEdge {
    ProgramDomainView::Dependency row;
    lapilli::OrderedSet<std::string> violating;
};

// Everything that the calls between functions say about modules and domains.
struct Dependencies {
    lapilli::OrderedMap<std::string, DomainModuleEdge> modules;
    lapilli::OrderedMap<std::string, DomainEdge> domains;

    [[nodiscard]] std::vector<ModuleDependency> between(const std::string& from,
                                                        const std::string& to) const {
        std::vector<ModuleDependency> rows;
        for (const auto& [key, edge] : modules)
            if (edge.from_domain == from && edge.to_domain == to) rows.push_back(edge.link);
        std::ranges::stable_sort(rows, [](const auto& a, const auto& b) {
            if (const int order = compare(a.from_module_id, b.from_module_id); order != 0)
                return order < 0;
            return compare(a.to_module_id, b.to_module_id) < 0;
        });
        return rows;
    }
};

CacheResult<domains::ProgramDomainGraph> derive(const core::AnalysisContext& ctx,
                                                const ProgramDomainInputs& inputs,
                                                const ModuleOfAnchor& modules,
                                                const domains::ProgramDomainConfig& config) {
    std::vector<domains::ProgramSymbol> symbols;
    for (const auto& fn : ctx.functions) {
        if (!fn.id || fn.id->value.empty()) continue;
        const auto& module = look_up(modules, fn.id->value);
        if (!module.empty())
            symbols.push_back({fn.id->value, module, repo_path_of(ctx, fn.source_range.file_path),
                               std::nullopt, std::nullopt});
    }
    lapilli::OrderedMap<std::string, double> coupling;
    for (const auto& edge : inputs.graph.edges) {
        const auto& from = look_up(modules, edge.from);
        const auto& to = look_up(modules, edge.to);
        if (from.empty() || to.empty() || from == to) continue;
        const bool ordered = lapilli::text::js_compare(from, to) <= 0;
        const auto key = ordered ? joined({from, to}) : joined({to, from});
        const auto* current = coupling.get(key);
        coupling.set(key,
                     (current != nullptr ? *current : 0) + static_cast<double>(weight_of(edge)));
    }
    const auto project = knowledge::normalize_id_segment(paths::basename(ctx.repo_path), "project");
    if (!project) return Unexpected{CacheError{std::string{to_string(project.error())}}};
    auto derived = domains::derive_program_domains({.project_id = *project,
                                                    .source_revision = "prepared",
                                                    .modules = inputs.evaluation.modules,
                                                    .symbols = symbols,
                                                    .config = config,
                                                    .coupling = &coupling});
    if (!derived) return Unexpected{CacheError{derived.error().message}};
    return std::move(*derived);
}

Dependencies dependencies_of(const ProgramDomainInputs& inputs, const ModuleOfAnchor& modules,
                             const domains::ProgramDomainGraph& derived,
                             const domains::LayerPolicy& policy) {
    Text by_anchor;
    Text by_module;
    Text layers;
    for (const auto& domain : derived.domains) {
        for (const auto& anchor : domain.code_symbol_ids)
            by_anchor.insert_or_assign(anchor, domain.id);
        for (const auto& module : domain.module_ids) by_module.insert_or_assign(module, domain.id);
        layers.insert_or_assign(domain.id, domain.layer);
    }
    Dependencies result;
    for (const auto& edge : inputs.graph.edges) {
        const auto& from_module = look_up(modules, edge.from);
        const auto& to_module = look_up(modules, edge.to);
        const auto& from_owner = look_up(by_module, from_module);
        const auto& to_owner = look_up(by_module, to_module);
        if (!from_module.empty() && !to_module.empty() && !from_owner.empty() &&
            !to_owner.empty()) {
            const auto key = joined({from_owner, to_owner, from_module, to_module});
            if (!result.modules.has(key))
                result.modules.set(key, {from_owner, to_owner, {from_module, to_module, 0}});
            result.modules.get(key)->link.weight += weight_of(edge);
        }
        const auto& from = look_up(by_anchor, edge.from);
        const auto& to = look_up(by_anchor, edge.to);
        if (from.empty() || to.empty() || from == to) continue;
        const auto key = joined({from, to});
        // A layer that the policy does not know cannot be judged, so it is no violation.
        const bool violation =
            policy.allows(look_up(layers, from), look_up(layers, to)) == std::optional{false};
        if (!result.domains.has(key)) result.domains.set(key, {{from, to, 0, violation, {}}, {}});
        auto& row = *result.domains.get(key);
        row.row.weight += weight_of(edge);
        if (violation) {
            row.violating.add(edge.from);
            row.violating.add(edge.to);
        }
    }
    return result;
}

std::vector<ProgramDomainDetail> details_of(const ProgramDomainInputs& inputs,
                                            const domains::ProgramDomainGraph& derived,
                                            const Dependencies& dependencies) {
    const auto& evaluation = inputs.evaluation;
    std::unordered_map<std::string_view, double> cohesion;
    for (const auto& item : evaluation.cohesion)
        cohesion.insert_or_assign(item.module_id, item.cohesion);
    std::unordered_map<std::string_view, std::size_t> misfits;
    for (const auto& item : evaluation.misfits) ++misfits[item.home_module];
    std::unordered_map<std::string_view, const knowledge::ProgramDomainCorrespondence*> owners;
    for (const auto& row : inputs.correspondence.program_domains)
        owners.insert_or_assign(row.program_domain_id, &row);
    std::vector<ProgramDomainDetail> details;
    for (const auto& domain : derived.domains) {
        ProgramDomainDetail detail;
        detail.id = domain.id;
        detail.layer = domain.layer;
        detail.module_ids = domain.module_ids;
        detail.code_symbol_ids = domain.code_symbol_ids;
        detail.modularity = evaluation.modularity;
        double sum = 0;
        for (const auto& id : domain.module_ids) {
            ProgramDomainDetail::Module module{id, std::nullopt, 0};
            if (const auto found = cohesion.find(id); found != cohesion.end())
                module.cohesion = found->second;
            if (const auto found = misfits.find(id); found != misfits.end())
                module.misfit_count = found->second;
            sum += module.cohesion.value_or(1);
            detail.misfit_count += module.misfit_count;
            detail.modules.push_back(std::move(module));
        }
        if (!domain.module_ids.empty())
            detail.cohesion = sum / static_cast<double>(domain.module_ids.size());
        detail.module_dependencies = dependencies.between(domain.id, domain.id);
        if (const auto found = owners.find(domain.id); found != owners.end()) {
            detail.business_domains = found->second->business_domains;
            detail.unlinked_code_symbol_count = found->second->unlinked_code_symbol_count;
            detail.unlinked_code_symbols = found->second->unlinked_code_symbols;
        }
        details.push_back(std::move(detail));
    }
    return details;
}

std::vector<ProgramDomainView::Layer> by_layer(std::vector<ProgramDomainDetail> details) {
    lapilli::OrderedMap<std::string, std::vector<ProgramDomainDetail>> groups;
    for (auto& detail : details) {
        if (!groups.has(detail.layer)) groups.set(detail.layer, {});
        groups.get(detail.layer)->push_back(std::move(detail));
    }
    std::vector<ProgramDomainView::Layer> layers;
    for (const auto& [layer, rows] : groups) layers.push_back({layer, rows});
    return layers;
}

Json class_diagram(const web::VisGraphView& classes) {
    auto nodes = Json::array();
    for (const auto& node : classes.nodes) nodes.push_back(web::detail::node_json(node));
    auto edges = Json::array();
    for (const auto& edge : classes.edges)
        if (std::ranges::any_of(
                kClassEdges, [&](std::string_view kind) { return edge.label.starts_with(kind); }))
            edges.push_back(web::detail::edge_json(edge));
    return {{"nodes", std::move(nodes)}, {"edges", std::move(edges)}};
}

// The task that the knowledge log records for a proposal.
std::optional<review::RefactoringProposal::Task> task_of(const knowledge::KnowledgeGraph* state,
                                                         const std::string& proposal) {
    using Status = review::RefactoringProposal::Task::Status;
    const auto* node = state != nullptr ? state->nodes.get(proposal) : nullptr;
    if (node == nullptr || !node->data || !node->data->is_object()) return std::nullopt;
    const auto task = node->data->find("task");
    if (task == node->data->end() || !task->is_object()) return std::nullopt;
    const auto id = task->find("id");
    const auto status = task->find("status");
    if (id == task->end() || !id->is_string() || status == task->end()) return std::nullopt;
    if (*status != "open" && *status != "done") return std::nullopt;
    return review::RefactoringProposal::Task{id->get<std::string>(),
                                             *status == "open" ? Status::Open : Status::Done};
}
} // namespace

CacheResult<ProgramDomainView> build_program_domain_view(const core::AnalysisContext& ctx,
                                                         const ProgramDomainInputs& inputs) {
    const auto config = domains::load_program_domain_config(ctx.repo_path);
    if (!config) return Unexpected{CacheError{config.error().message}};
    ModuleOfAnchor modules;
    for (const auto& module : inputs.evaluation.modules)
        for (const auto& anchor : module.anchors) modules.insert_or_assign(anchor.value, module.id);
    const auto derived = derive(ctx, inputs, modules, *config);
    if (!derived) return Unexpected{derived.error()};
    const auto dependencies =
        dependencies_of(inputs, modules, *derived, domains::build_layer_policy(*config));

    ProgramDomainView view;
    view.layers = by_layer(details_of(inputs, *derived, dependencies));
    for (const auto& row : derived->diagnostics)
        view.diagnostics.push_back({row.module_id, row.symbol_ids});
    view.class_diagram = class_diagram(inputs.graph.views.class_view);
    view.modularity = inputs.evaluation.modularity;
    std::vector<LayerViolation> violations;
    for (const auto& [key, edge] : dependencies.domains) {
        auto row = edge.row;
        row.modules = dependencies.between(row.from, row.to);
        if (row.layer_violation)
            violations.push_back({row.from, row.to, row.weight, edge.violating.values()});
        view.dependencies.push_back(std::move(row));
    }
    std::ranges::stable_sort(view.dependencies, [](const auto& a, const auto& b) {
        if (const int order = compare(a.from, b.from); order != 0) return order < 0;
        return compare(a.to, b.to) < 0;
    });
    auto proposals = review::build_refactoring_proposals(
        refactoring_signals(ctx, inputs.evaluation, violations, modules, inputs.review));
    if (!proposals) return Unexpected{CacheError{proposals.error().message}};
    view.proposals = std::move(*proposals);
    for (auto& proposal : view.proposals)
        proposal.task = task_of(inputs.knowledge_state, proposal.proposal_id);
    return view;
}

} // namespace anatomia::web_cache
