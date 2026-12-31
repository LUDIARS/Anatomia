// @spec エントリポイントのトレースグラフ
#include "entrypoints/derive.hpp"

#include "core/analyze.hpp"
#include "entrypoints/definition.hpp"
#include "entrypoints/names.hpp"
#include "frameworks/scan_text.hpp"
#include "graph/traverse.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <set>
#include <utility>

namespace anatomia::entrypoints {
namespace {
using frameworks::scan::compare;
using Names = std::set<std::string, lapilli::text::JsLess>;

struct SymbolFacts {
    std::string name;
    std::string path;
};
using Facts = lapilli::OrderedMap<AnchorId, SymbolFacts>;
using Frontiers = std::map<std::string, std::vector<EntryPointFrontier>>;

constexpr std::array<std::string_view, 4> kReasons{"abstract-no-impl", "external-type",
                                                   "unresolved-receiver", "no-local-candidate"};

std::string_view reason_name(UnresolvedReason reason) {
    return kReasons.at(static_cast<std::size_t>(reason));
}

// Dropped calls stay on the node, so "cannot follow" never reads as "does not reach".
Frontiers frontiers_of(std::span<const UnresolvedCall> unresolved) {
    Frontiers result;
    for (const auto& call : unresolved) {
        auto receiver = call.receiver_type;
        if (receiver && receiver->empty()) receiver.reset();
        result[call.from.value].push_back({call.callee_name, std::move(receiver), call.reason});
    }
    for (auto& [anchor, calls] : result) {
        std::ranges::stable_sort(calls, [](const auto& left, const auto& right) {
            if (const auto order = compare(left.callee_name, right.callee_name)) return order < 0;
            if (const auto order = compare(left.receiver_type.value_or(""),
                                           right.receiver_type.value_or("")))
                return order < 0;
            return compare(reason_name(left.reason), reason_name(right.reason)) < 0;
        });
    }
    return result;
}

Facts symbol_facts(const core::AnalysisContext& context) {
    Facts facts;
    for (const auto& function : context.functions) {
        if (!function.id || function.id->value.empty()) continue;
        facts.set(*function.id, {function.name,
                                 frameworks::scan::relative(context.repo_path,
                                                            function.source_range.file_path)});
    }
    return facts;
}

// Folds the per-entry shortest-path trees into one graph.
class Fold {
public:
    explicit Fold(const DeriveEntryPointGraphInput& input)
        : input_(input), facts_(symbol_facts(input.context)) {
        if (const auto& calls = input.context.graph.raw().unresolved) frontiers_ = frontiers_of(*calls);
        diagnostics_ = input.manifest.diagnostics;
        const auto depth = input.manifest.config.traversal.max_depth;
        options_.edge_kinds = input.manifest.config.traversal.edge_kinds;
        if (depth < static_cast<double>(std::numeric_limits<std::size_t>::max()))
            options_.max_depth = depth > 0 ? static_cast<std::size_t>(depth) : 0;
    }

    void add(const EntryPoint& entry) {
        const std::array roots{entry.symbol.anchor};
        const auto reach = graph::reach_from(input_.context.graph, roots, options_);
        if (reach.depth_limited) {
            const auto cap =
                lapilli::json::number_to_js_string(input_.manifest.config.traversal.max_depth);
            diagnostics_.push_back({EntryPointDiagnosticKind::MaxDepth,
                                    "entry " + entry.symbol.name +
                                        " hit the traversal depth cap (" + cap + ")",
                                    entry.id});
        }
        EntryPointSummary summary{.id = entry.id,
                                  .classes = entry.classes,
                                  .detector = entry.detector,
                                  .symbol = entry.symbol,
                                  .phase = entry.phase,
                                  .reached = reach.steps.size(),
                                  .activates_domains = {}};
        if (summary.phase && summary.phase->empty()) summary.phase.reset();
        Names business;
        Names program;
        std::vector<std::pair<AnchorId, graph::ReachStep>> steps;
        for (const auto& [anchor, step] : reach.steps) steps.emplace_back(anchor, step);
        std::ranges::stable_sort(steps, [](const auto& left, const auto& right) {
            return compare(left.first.value, right.first.value) < 0;
        });
        for (const auto& [anchor, step] : steps) {
            const auto& node = visit(entry.id, anchor, step);
            if (node.owner) business.insert(*node.owner);
            if (node.program_domain) program.insert(*node.program_domain);
            summary.max_distance = std::max(summary.max_distance, step.distance);
            summary.frontier_count += node.frontier.size();
        }
        summary.activates_domains.business.assign(business.begin(), business.end());
        summary.activates_domains.program.assign(program.begin(), program.end());
        summaries_.push_back(std::move(summary));
    }

    EntryPointGraph finish(std::string fingerprint) {
        EntryPointGraph graph;
        graph.project_id = input_.project_id;
        graph.source_revision = input_.source_revision;
        graph.definition_fingerprint = std::move(fingerprint);
        graph.entries = std::move(summaries_);
        std::ranges::stable_sort(graph.entries, [](const auto& left, const auto& right) {
            return compare(left.id, right.id) < 0;
        });
        for (const auto& [anchor, fact] : facts_)
            if (!nodes_.contains(anchor.value))
                graph.unrooted.push_back({anchor.value, fact.name, fact.path});
        std::ranges::stable_sort(graph.unrooted, [](const auto& left, const auto& right) {
            return compare(left.anchor, right.anchor) < 0;
        });
        for (auto& [anchor, node] : nodes_) {
            unique_sorted(node.reached_from);
            graph.nodes.push_back(std::move(node));
        }
        std::ranges::stable_sort(graph.nodes, [](const auto& left, const auto& right) {
            return compare(left.anchor, right.anchor) < 0;
        });
        for (auto& [key, edge] : edges_) {
            unique_sorted(edge.on_tree_of);
            graph.edges.push_back(std::move(edge));
        }
        std::ranges::stable_sort(graph.edges, [](const auto& left, const auto& right) {
            const auto order = compare(left.from, right.from);
            return order != 0 ? order < 0 : compare(left.to, right.to) < 0;
        });
        graph.diagnostics = std::move(diagnostics_);
        std::ranges::stable_sort(graph.diagnostics, diagnostic_before);
        return graph;
    }

private:
    static bool diagnostic_before(const EntryPointDiagnostic& left,
                                  const EntryPointDiagnostic& right) {
        const auto kind = [](const auto& item) {
            return detail::kDiagnostics.at(static_cast<std::size_t>(item.kind));
        };
        if (const auto order = compare(kind(left), kind(right))) return order < 0;
        if (const auto order = compare(left.entry_id.value_or(""), right.entry_id.value_or("")))
            return order < 0;
        return compare(left.message, right.message) < 0;
    }

    static void unique_sorted(std::vector<std::string>& values) {
        const Names names(values.begin(), values.end());
        values.assign(names.begin(), names.end());
    }

    const EntryPointNode& visit(const std::string& entry, const AnchorId& anchor,
                                const graph::ReachStep& step) {
        const auto [found, inserted] = nodes_.try_emplace(anchor.value);
        auto& node = found->second;
        if (inserted) {
            const auto* fact = facts_.get(anchor);
            node.anchor = anchor.value;
            node.name = fact ? fact->name : anchor.value;
            if (fact) node.path = fact->path;
            if (const auto calls = frontiers_.find(anchor.value); calls != frontiers_.end())
                node.frontier = calls->second;
            if (input_.coloring) {
                if (const auto* owner = input_.coloring->owner.get(anchor)) node.owner = *owner;
                if (const auto* domain = input_.coloring->program_domain.get(anchor))
                    node.program_domain = *domain;
            }
        }
        node.reached_from.push_back(entry);
        node.distance.set(entry, step.distance);
        if (!step.via) return node;
        node.via.set(entry, step.via->value);
        auto& edge = edges_[{step.via->value, anchor.value}];
        if (edge.on_tree_of.empty()) {
            edge.from = step.via->value;
            edge.to = anchor.value;
            edge.kind = step.via_kind.value_or(EdgeKind::Calls);
        }
        edge.on_tree_of.push_back(entry);
        return node;
    }

    const DeriveEntryPointGraphInput& input_;
    Facts facts_;
    Frontiers frontiers_;
    graph::ReachOptions options_;
    std::map<std::string, EntryPointNode> nodes_;
    std::map<std::pair<std::string, std::string>, EntryPointEdge> edges_;
    std::vector<EntryPointSummary> summaries_;
    std::vector<EntryPointDiagnostic> diagnostics_;
};
} // namespace

Expected<EntryPointGraph, EntryPointFailure> derive_entry_point_graph(
    const DeriveEntryPointGraphInput& input) {
    Fold fold{input};
    for (const auto& entry : input.manifest.entries) fold.add(entry);
    auto fingerprint = detail::definition_fingerprint(input.manifest);
    if (!fingerprint) return Unexpected{std::move(fingerprint).error()};
    return fold.finish(std::move(*fingerprint));
}
} // namespace anatomia::entrypoints
