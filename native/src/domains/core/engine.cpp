#include "domains/core/engine.hpp"

#include "domains/core/predicate.hpp"
#include "graph/query.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <map>
#include <set>
namespace anatomia::domains {
namespace {
using Violations = std::vector<Violation>;
using Ids = std::vector<AnchorId>;
using Adjacency = lapilli::OrderedMap<AnchorId, Ids>;
using Result = Expected<Violations, DomainDiagnostic>;
struct Vertex {
    std::size_t index = 0;
    std::size_t low = 0;
    bool stacked = false;
};
struct Frame {
    AnchorId id;
    std::size_t next = 0;
};
// An explicit DFS stack preserves Tarjan component order without recursive graph traversal.
struct Components {
    std::vector<Ids> result;
    std::map<AnchorId, Vertex> vertices;
    Ids stack;
    std::vector<Frame> work;
    void enter_node(const AnchorId& id) {
        const auto index = vertices.size();
        vertices.emplace(id, Vertex{index, index, true});
        stack.push_back(id);
        work.push_back({id});
    }
    void finish_component(const AnchorId& id, const Ids& out) {
        auto& vertex = vertices.at(id);
        if (vertex.low == vertex.index) {
            Ids group;
            do {
                vertices.at(stack.back()).stacked = false;
                group.push_back(std::move(stack.back()));
                stack.pop_back();
            } while (group.back() != id);
            if (group.size() > 1 || std::ranges::find(out, id) != out.end())
                result.push_back(std::move(group));
        }
        work.pop_back();
        if (!work.empty()) {
            auto& parent = vertices.at(work.back().id);
            parent.low = std::min(parent.low, vertex.low);
        }
    }
    void visit_edge(const Adjacency& adj) {
        auto& frame = work.back();
        const auto& out = *adj.get(frame.id);
        if (frame.next == out.size()) {
            finish_component(frame.id, out);
            return;
        }
        const auto& child = out[frame.next++];
        const auto found = vertices.find(child);
        if (found == vertices.end())
            enter_node(child);
        else if (found->second.stacked) {
            auto& current = vertices.at(frame.id);
            current.low = std::min(current.low, found->second.index);
        }
    }
    std::vector<Ids> find_cycles(const Adjacency& adj) {
        for (const auto& [start, edges] : adj) {
            if (vertices.contains(start)) continue;
            enter_node(start);
            while (!work.empty()) visit_edge(adj);
        }
        return std::move(result);
    }
};
struct Evaluation {
    const graph::CodeGraphQuery& graph;
    const EvaluateOptions& options;
    bool node_matches(const CodeNode& node, const NodeFilter& filter) const {
        auto result = matches_filter(node, filter, {options.repo_root});
        if (!result) throw result.error();
        return *result;
    }
    Violation make_violation(Ids ids, std::string message) const {
        return {options.rule_id, std::move(ids), std::move(message), options.severity};
    }
    // Report forbidden edges in node and outgoing edge order.
    Result operator()(const Predicate::EdgeForbidden& pred) const {
        constexpr std::array<std::string_view, 7> kKinds{
            "calls", "depends", "reads", "writes", "implements", "overrides", "includes"};
        Violations result;
        for (const auto& [id, node] : graph.raw().nodes) {
            if (!node_matches(node, pred.from)) continue;
            const auto* edges = graph.raw().adjacency.get(id);
            if (!edges) continue;
            for (const auto& edge : *edges) {
                if (edge.kind != pred.kind) continue;
                const auto* target = graph.get_node(edge.to);
                if (target && node_matches(*target, pred.to))
                    result.push_back(make_violation(
                        {id, edge.to},
                        "forbidden " + std::string(kKinds.at(static_cast<std::size_t>(pred.kind))) +
                            " edge: " + node.name + " -> " + target->name));
            }
        }
        return result;
    }
    // Count incoming and outgoing edges separately, respecting optional kind filters.
    template <class Cap>
    Result check_fan_limit(const Cap& pred, bool incoming) const {
        Violations result;
        const auto& adj = incoming ? graph.raw().reverse_adjacency : graph.raw().adjacency;
        for (const auto& [id, node] : graph.raw().nodes) {
            if (!node_matches(node, pred.target)) continue;
            const auto* edges = adj.get(id);
            const auto count =
                edges ? std::ranges::count_if(
                            *edges,
                            [&](const Edge& edge) { return !pred.kind || pred.kind == edge.kind; })
                      : 0;
            if (static_cast<double>(count) > pred.max)
                result.push_back(
                    make_violation({id}, node.name + " fan-" + (incoming ? "in" : "out") + "=" +
                                             std::to_string(count) + " exceeds cap " +
                                             lapilli::json::number_to_js_string(pred.max)));
        }
        return result;
    }
    Result operator()(const Predicate::FanInCap& pred) const { return check_fan_limit(pred, true); }
    Result operator()(const Predicate::FanOutCap& pred) const {
        return check_fan_limit(pred, false);
    }
    // Only edges with both endpoints in the selected scope can take part in a cycle.
    Adjacency scoped_graph(const Predicate::NoCycle& pred) const {
        Adjacency adj;
        for (const auto& [id, node] : graph.raw().nodes)
            if (node_matches(node, pred.scope)) adj.set(id, {});
        for (auto& [id, targets] : adj) {
            if (const auto* edges = graph.raw().adjacency.get(id))
                for (const auto& edge : *edges)
                    if ((!pred.kind || pred.kind == edge.kind) && adj.has(edge.to))
                        targets.push_back(edge.to);
        }
        return adj;
    }
    Result operator()(const Predicate::NoCycle& pred) const {
        const auto adj = scoped_graph(pred);
        Violations result;
        for (const auto& ids : Components{}.find_cycles(adj)) {
            std::vector<std::string> names;
            for (const auto& id : ids) names.push_back(graph.get_node(id)->name);
            result.push_back(
                make_violation(ids, "cycle among: " + lapilli::text::js_join(names, " -> ")));
        }
        return result;
    }
    Result operator()(const Predicate::TemplatePredicate& pred) const {
        if (!options.template_resolver)
            return Unexpected(DomainDiagnostic{DomainError::UnknownTemplate,
                                               "evaluatePredicate: TemplatePredicate \"" +
                                                   pred.template_id +
                                                   "\" needs a templateResolver"});
        return options.template_resolver(pred.template_id, graph, options.rule_id);
    }
    Result operator()(const Predicate::And& pred) const {
        Violations result;
        for (const auto& child : pred.children) {
            const auto part = std::visit(*this, child.value);
            if (!part) return part;
            result.insert(result.end(), part->begin(), part->end());
        }
        return result;
    }
    // A single successful branch satisfies Or. Otherwise preserve each branch as evidence.
    Result operator()(const Predicate::Or& pred) const {
        lapilli::OrderedSet<AnchorId> anchors;
        std::vector<std::string> branches;
        for (const auto& child : pred.children) {
            auto part = std::visit(*this, child.value);
            if (!part || part->empty()) return part;
            std::vector<std::string> reasons;
            for (const auto& entry : *part) {
                for (const auto& id : entry.anchors) anchors.add(id);
                reasons.push_back(entry.evidence);
            }
            branches.push_back(lapilli::text::js_join(reasons, "; "));
        }
        if (branches.empty()) return Violations{};
        return Violations{
            make_violation(anchors.values(),
                           "all Or-branches violated: " + lapilli::text::js_join(branches, " | "))};
    }
    Result operator()(const Predicate::Not& pred) const {
        constexpr std::array<std::string_view, 8> kNames{
            "EdgeForbidden",     "FanInCap", "FanOutCap", "NoCycle",
            "TemplatePredicate", "And",      "Or",        "Not"};
        if (!pred.child)
            return Unexpected(
                DomainDiagnostic{DomainError::InvalidDefinition, "missing Not child"});
        const auto inner = std::visit(*this, pred.child->value);
        if (!inner) return inner;
        if (!inner->empty()) return Violations{};
        return Violations{make_violation({}, "Not: inner predicate \"" +
                                                 std::string(kNames.at(pred.child->value.index())) +
                                                 "\" held (forbidden)")};
    }
};
} // namespace
Result evaluate_predicate(const Predicate& predicate, const graph::CodeGraphQuery& graph,
                          const EvaluateOptions& options) {
    try {
        return std::visit(Evaluation{graph, options}, predicate.value);
    } catch (const DomainDiagnostic& error) {
        return Unexpected(error);
    }
}
} // namespace anatomia::domains
