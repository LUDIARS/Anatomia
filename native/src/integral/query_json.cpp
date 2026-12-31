#include "integral/query_json.hpp"

namespace anatomia::integral {
std::string_view to_string(IntegralError error) noexcept {
    switch (error) {
        case IntegralError::Graph: return "graph";
        case IntegralError::Digest: return "digest";
        case IntegralError::Cache: return "cache";
        case IntegralError::Judge: return "judge";
        case IntegralError::Decode: return "decode";
    }
    return "integral";
}
namespace detail {
namespace {
std::string climb_name(IntegralRange::Climb value) {
    using Step = IntegralRange::Climb;
    switch (value) {
        case Step::Function: return "function";
        case Step::Module: return "module";
        case Step::Domain: return "domain";
        case Step::Scene: return "scene";
        case Step::SceneAdjacent: return "scene-adjacent";
    }
    return {};
}
} // namespace
std::string via_name(IntegralAnchor::Via via) {
    using Step = IntegralAnchor::Via;
    switch (via) {
        case Step::Seed: return "seed";
        case Step::Radius: return "radius";
        case Step::Module: return "module";
        case Step::Domain: return "domain";
        case Step::Scene: return "scene";
    }
    return {};
}
std::string stop_name(IntegralResult::StopReason reason) {
    using Reason = IntegralResult::StopReason;
    switch (reason) {
        case Reason::Complete: return "complete";
        case Reason::MaxNodes: return "maxNodes";
        case Reason::BudgetMs: return "budgetMs";
    }
    return {};
}
Json range_json(const IntegralRange& range) {
    Json out = Json::object();
    if (range.max_hops) out["maxHops"] = *range.max_hops;
    if (range.max_nodes) out["maxNodes"] = *range.max_nodes;
    if (range.budget_ms) out["budgetMs"] = *range.budget_ms;
    if (range.climb) out["climb"] = climb_name(*range.climb);
    return out;
}
} // namespace detail
} // namespace anatomia::integral
