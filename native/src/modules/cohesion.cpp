#include "modules/cohesion.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>

namespace anatomia::modules {
namespace {

void walk_ties(std::span<const Edge> edges, const ModuleIndex& index, const auto& visit) {
    for (const auto& edge : edges) {
        if (edge.kind != EdgeKind::Calls && edge.kind != EdgeKind::Reads &&
            edge.kind != EdgeKind::Writes)
            continue;
        const auto* from = index.get(edge.from);
        const auto* to = index.get(edge.to);
        if (from && to) visit(edge, *from, *to);
    }
}

using Ties = lapilli::OrderedMap<std::string, std::size_t>;
void bump(Ties& ties, const std::string& id) { ties.set(id, ties.get_copy(id).value_or(0) + 1); }
} // namespace

std::vector<ModuleCohesion> module_cohesion(std::span<const ModuleUnit> modules,
                                            std::span<const Edge> edges, const ModuleIndex& index) {
    std::map<std::string, ModuleCohesion> counts;
    walk_ties(edges, index, [&](const Edge&, const auto& from, const auto& to) {
        if (from == to)
            ++counts[from].internal_edges;
        else {
            ++counts[from].outgoing_external;
            ++counts[to].incoming_external;
        }
    });
    std::vector<ModuleCohesion> out;
    for (const auto& unit : modules) {
        auto row = counts[unit.id];
        row.module_id = unit.id;
        row.size = unit.anchors.size();
        const auto total = row.internal_edges + row.outgoing_external;
        if (total)
            row.cohesion = static_cast<double>(row.internal_edges) / static_cast<double>(total);
        out.push_back(std::move(row));
    }
    std::ranges::sort(out, lapilli::text::JsLess{}, &ModuleCohesion::module_id);
    return out;
}

std::vector<MisfitFunction> misfit_functions(std::span<const ModuleUnit> modules,
                                             std::span<const Edge> edges, const ModuleIndex& index,
                                             const NameOf& name_of) {
    std::map<AnchorId, Ties> ties;
    walk_ties(edges, index, [&](const Edge& edge, const auto& from, const auto& to) {
        bump(ties[edge.from], to);
        bump(ties[edge.to], from);
    });
    std::vector<MisfitFunction> out;
    for (const auto& unit : modules) {
        for (const auto& anchor : unit.anchors) {
            auto item = ties.find(anchor);
            if (item == ties.end()) continue;
            const auto home = item->second.get_copy(unit.id).value_or(0);
            auto score = home;
            std::string best;
            for (const auto& [id, count] : item->second) {
                if (count <= score) continue;
                score = count;
                best = id;
            }
            if (!best.empty()) out.push_back({anchor, name_of(anchor), unit.id, best, home, score});
        }
    }
    std::ranges::sort(out, [](const auto& a, const auto& b) {
        const auto left = a.attracted_ties - a.home_ties;
        const auto right = b.attracted_ties - b.home_ties;
        return left != right ? left > right
                             : lapilli::text::js_compare(a.anchor.value, b.anchor.value) < 0;
    });
    return out;
}

double modularity(std::span<const ModuleUnit> modules, std::span<const Edge> edges,
                  const ModuleIndex& index) {
    std::map<std::string, double> degree;
    std::map<std::string, double> internal;
    double total = 0;
    walk_ties(edges, index, [&](const Edge&, const auto& from, const auto& to) {
        ++total;
        ++degree[from];
        ++degree[to];
        if (from == to) ++internal[from];
    });
    if (total == 0) return 0;
    double score = 0;
    for (const auto& unit : modules) {
        const auto ratio = degree[unit.id] / (2 * total);
        score += internal[unit.id] / total - ratio * ratio;
    }
    return score;
}

ModuleEvaluation evaluate_modules(std::span<const ModuleUnit> modules, std::span<const Edge> edges,
                                  const ModuleIndex& index, const NameOf& name_of,
                                  ModuleGranularity granularity) {
    return {granularity,
            {modules.begin(), modules.end()},
            module_cohesion(modules, edges, index),
            misfit_functions(modules, edges, index, name_of),
            modularity(modules, edges, index)};
}
} // namespace anatomia::modules
