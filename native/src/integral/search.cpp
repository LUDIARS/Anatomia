#include "integral/search.hpp"

#include "core/analyze.hpp"
#include "domains/core/detect.hpp"
#include "graph/query.hpp"
#include "integral/query_json.hpp"
#include "integral/resolve.hpp"
#include "modules/types.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <chrono>
#include <deque>
#include <map>
#include <set>

namespace anatomia::integral {
namespace {
using Via = IntegralAnchor::Via;
using Climb = IntegralRange::Climb;
using Stop = IntegralResult::StopReason;
using Names = std::set<std::string, lapilli::text::JsLess>;
using Detection = domains::DetectionResult;
using Selection = lapilli::OrderedMap<AnchorId, Via>;
using Clock = std::chrono::steady_clock;

std::string forward(std::string path) {
    std::ranges::replace(path, '\\', '/');
    return path;
}
double elapsed(Clock::time_point start) {
    return static_cast<double>(
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
}

struct ModuleLookup {
    modules::ModuleIndex owner;
    std::map<std::string, IntegralModule> data;
};
ModuleLookup modules_for(const graph::CodeGraph& graph, const modules::ModuleEvaluation* eval) {
    ModuleLookup lookup;
    if (eval) {
        for (const auto& module : eval->modules) {
            lookup.data[module.id] = {module.id, module.label, module.anchors, {}, false};
            for (const auto& anchor : module.anchors) lookup.owner.set(anchor, module.id);
        }
        for (const auto& score : eval->cohesion)
            lookup.data[score.module_id].cohesion = score.cohesion;
        return lookup;
    }
    for (const auto& [id, node] : graph.nodes) {
        const auto path = forward(node.source_range.file_path);
        const auto slash = path.rfind('/');
        const auto dir = slash == std::string::npos ? "." : path.substr(0, slash);
        auto& module = lookup.data[dir];
        const auto last = dir.rfind('/');
        module.id = dir;
        module.label =
            last == std::string::npos || last + 1 == dir.size() ? dir : dir.substr(last + 1);
        module.anchors.push_back(id);
        lookup.owner.set(id, dir);
    }
    return lookup;
}

struct Search {
    const graph::CodeGraph& graph;
    const IntegralRange& range;
    IntegralResult& result;
    Selection selected;

    bool add(const AnchorId& id, Via via) {
        if (!graph.nodes.has(id)) return true;
        if (auto* prior = selected.get(id)) {
            *prior = std::min(*prior, via);
            return true;
        }
        if (static_cast<double>(selected.size()) >= range.max_nodes.value_or(400)) {
            result.stop_reason = Stop::MaxNodes;
            return false;
        }
        selected.set(id, via);
        return true;
    }
    // Walk outgoing then incoming edges per breadth level. A fractional hop limit is compared
    // directly with the depth, as in the Node API. Stop immediately on the first omitted node.
    void radius(const AnchorId& seed) {
        std::set<AnchorId> visited{seed};
        std::deque<std::pair<AnchorId, double>> queue{{seed, 0}};
        while (!queue.empty()) {
            const auto [current, depth] = queue.front();
            queue.pop_front();
            if (depth >= range.max_hops.value_or(2)) continue;
            for (const auto* edges :
                 {graph.adjacency.get(current), graph.reverse_adjacency.get(current)}) {
                if (!edges) continue;
                for (const auto& edge : *edges) {
                    const auto& next = edge.to == current ? edge.from : edge.to;
                    if (!visited.insert(next).second) continue;
                    if (!add(next, Via::Radius)) return;
                    queue.emplace_back(next, depth + 1);
                }
            }
        }
    }

    std::vector<AnchorId> members(std::span<const AnchorId> ids) const {
        std::vector<AnchorId> out;
        for (const auto& id : ids)
            if (selected.has(id)) out.push_back(id);
        std::ranges::sort(out, lapilli::text::JsLess{}, &AnchorId::value);
        return out;
    }
};

Names expand_scenes(Search& search, const std::vector<const Detection*>& direct,
                    const Names& semantic, const SceneModel& model, const IntegralGraphHint& hint) {
    std::map<std::string, SceneRef, lapilli::text::JsLess> refs;
    Names homes;
    for (const auto* d : direct) {
        homes.insert(d->domain);
        for (const auto& scene : model.scenes_for_domain(d->domain)) refs[scene.id] = scene;
    }
    if (hint.known_scenes) {
        for (const auto& id : *hint.known_scenes) {
            if (const auto* scene = model.scene_by_id(id)) refs[id] = *scene;
        }
    }
    Names adjacent;
    for (const auto& [id, scene] : refs) {
        IntegralScene entry{id, scene.label, {}, {}};
        for (const auto& name : scene.domains) {
            if (!semantic.contains(name)) continue;
            entry.domains.push_back(name);
            if (!homes.contains(name)) adjacent.insert(name);
        }
        if (entry.domains.size() == 1 && homes.contains(entry.domains.front()))
            entry.coincides_with_domain = entry.domains.front();
        search.result.scenes.push_back(std::move(entry));
    }
    return adjacent;
}

void expand_domains(Search& search, const std::vector<Detection>& domains, const SceneModel& scenes,
                    const IntegralGraphHint& hint, const std::set<AnchorId>& seeds, Climb climb) {
    Names semantic;
    std::vector<const Detection*> direct;
    std::set<const Detection*> by_anchor;
    for (const auto& d : domains) {
        if (d.role == domains::DomainRole::Policy) continue;
        semantic.insert(d.domain);
        const auto hit =
            std::ranges::any_of(d.implementors, [&](const auto& id) { return seeds.contains(id); });
        if (hit) by_anchor.insert(&d);
        if (!hit && (!hint.known_domains ||
                     std::ranges::find(*hint.known_domains, d.domain) == hint.known_domains->end()))
            continue;
        direct.push_back(&d);
        for (const auto& id : d.implementors) search.add(id, Via::Domain);
    }
    Names adjacent;
    if (climb >= Climb::Scene) adjacent = expand_scenes(search, direct, semantic, scenes, hint);
    if (climb != Climb::SceneAdjacent) adjacent.clear();
    for (const auto& d : domains) {
        if (d.role == domains::DomainRole::Policy || !adjacent.contains(d.domain)) continue;
        for (const auto& id : d.implementors) search.add(id, Via::Scene);
    }
    Names seen;
    for (const auto* d : direct) {
        auto ids = search.members(d->implementors);
        if (ids.empty() && !by_anchor.contains(d)) continue;
        if (seen.insert(d->domain).second)
            search.result.domains.push_back(
                {d->domain, IntegralDomain::Via::Direct, std::move(ids)});
    }
    for (const auto& d : domains) {
        if (d.role != domains::DomainRole::Policy && adjacent.contains(d.domain) &&
            seen.insert(d.domain).second) {
            search.result.domains.push_back(
                {d.domain, IntegralDomain::Via::SceneAdjacent, search.members(d.implementors)});
        }
    }
    std::ranges::sort(search.result.domains, lapilli::text::JsLess{}, &IntegralDomain::name);
}

void evidence(Search& search, const IntegralContext& ctx, const ModuleLookup& modules,
              const lapilli::OrderedSet<std::string>& homes) {
    Names files;
    Names surfaced;
    auto& out = search.result;
    for (const auto& [id, via] : search.selected) {
        const auto* node = ctx.graph.get_node(id);
        if (!node) continue;
        const auto& range = node->source_range;
        out.anchors.push_back({id, node->name, range.file_path, range.start.line, via});
        files.insert(forward(range.file_path));
        if (const auto* module = modules.owner.get(id)) surfaced.insert(*module);
    }
    std::ranges::sort(out.anchors, lapilli::text::JsLess{},
                      [](const auto& a) -> const std::string& { return a.id.value; });
    for (const auto& name : surfaced) {
        auto module = modules.data.at(name);
        module.is_home = homes.has(name);
        module.anchors = search.members(module.anchors);
        out.modules.push_back(std::move(module));
    }
    if (ctx.links && ctx.spec_clauses) {
        std::map<std::string, const SpecClause*, lapilli::text::JsLess> clauses;
        Names ids;
        for (const auto& clause : *ctx.spec_clauses) clauses[clause.id] = &clause;
        for (const auto& link : *ctx.links) {
            if (search.selected.has(link.from) || files.contains(forward(link.from.value)))
                ids.insert(link.to);
        }
        for (const auto& id : ids)
            if (clauses.contains(id)) out.spec_clauses.push_back(*clauses.at(id));
    }
    if (ctx.rules) {
        Names owners;
        for (const auto& d : out.domains) owners.insert(d.name);
        for (const auto& rule : *ctx.rules) {
            if (owners.contains(rule.id.substr(0, rule.id.find('/')))) out.rules.push_back(rule);
        }
        std::ranges::stable_sort(out.rules, lapilli::text::JsLess{}, &Rule::id);
    }
}
} // namespace

IntegralContext context_of(const core::AnalysisContext& analysis) {
    const auto borrow = [](const auto& phase) { return phase ? &*phase : nullptr; };
    return {analysis.graph,         borrow(analysis.domains),
            &analysis.functions,    borrow(analysis.spec_clauses),
            borrow(analysis.links), borrow(analysis.rules)};
}

Expected<std::string, IntegralError> integral_content_key(std::span<const AnchorId> seeds,
                                                          const Json& range,
                                                          std::span<const Json> others) {
    std::vector<Json> ids;
    for (const auto& seed : seeds) ids.emplace_back(seed.value);
    ids.insert(ids.end(), others.begin(), others.end());
    std::ranges::stable_sort(ids, lapilli::text::JsLess{}, detail::to_js_string);
    const Json data = {{"seeds", ids}, {"range", range}};
    try {
        return lapilli::crypto::sha256_hex(lapilli::json::stringify(data));
    } catch (const lapilli::crypto::CryptoError&) {
        return Unexpected{IntegralError::Digest};
    }
}

Expected<IntegralResult, IntegralError> integral_search(
    const IntegralContext& ctx, const IntegralQuery& query, const SceneModel& scenes,
    const modules::ModuleEvaluation* module_eval) {
    const auto start = Clock::now();
    const auto range = query.range.value_or(IntegralRange{});
    const auto hint = query.graph.value_or(IntegralGraphHint{});
    const auto climb = range.climb.value_or(Climb::SceneAdjacent);
    const auto over = [&] { return elapsed(start) > range.budget_ms.value_or(10000); };
    const std::vector<Detection> empty;
    const auto& domains = ctx.domains ? *ctx.domains : empty;
    const auto modules = modules_for(ctx.graph.raw(), module_eval);
    auto resolved = resolve_seeds(query.entry, {ctx.graph, domains, scenes});
    if (!resolved) return Unexpected{resolved.error()};
    if (hint.seed_anchors)
        resolved->insert(resolved->end(), hint.seed_anchors->begin(), hint.seed_anchors->end());
    std::ranges::sort(*resolved, lapilli::text::JsLess{}, &AnchorId::value);
    resolved->erase(std::ranges::unique(*resolved).begin(), resolved->end());
    IntegralResult out;
    out.query = query;
    Search search{ctx.graph.raw(), range, out, {}};
    lapilli::OrderedSet<std::string> homes;
    for (const auto& id : *resolved) {
        if (ctx.graph.get_node(id)) {
            out.seeds.push_back(id);
            search.add(id, Via::Seed);
        }
        if (const auto* owner = modules.owner.get(id)) homes.add(*owner);
    }
    if (!over()) {
        for (const auto& id : *resolved) {
            if (over()) {
                out.stop_reason = Stop::BudgetMs;
                break;
            }
            search.radius(id);
        }
    }
    if (climb >= Climb::Module) {
        for (const auto& home : homes)
            for (const auto& anchor : modules.data.at(home).anchors)
                search.add(anchor, Via::Module);
    }
    if (climb >= Climb::Domain)
        expand_domains(search, domains, scenes, hint, {resolved->begin(), resolved->end()}, climb);
    evidence(search, ctx, modules, homes);
    if (out.stop_reason == Stop::Complete && over()) out.stop_reason = Stop::BudgetMs;
    out.truncated = out.stop_reason != Stop::Complete;
    const auto key = integral_content_key(*resolved, detail::range_json(range), hint.other_seeds);
    if (!key) return Unexpected{key.error()};
    out.content_key = *key;
    out.elapsed_ms = elapsed(start);
    return out;
}
} // namespace anatomia::integral
