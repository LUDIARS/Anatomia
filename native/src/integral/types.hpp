#pragma once

#include "common/types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::integral {

enum class IntegralError : std::uint8_t { Graph, Digest, Cache, Judge, Decode };
// Return a stable diagnostic label for a search failure.
[[nodiscard]] std::string_view to_string(IntegralError error) noexcept;

enum class IntegralScope { Function, Domain, Scene };

// Optional seed anchors and known domains or scenes supplied by the caller.
struct IntegralGraphHint {
    // The object as the caller sent it. The report repeats it with its own keys and order.
    std::optional<Json> source;
    std::optional<std::vector<AnchorId>> seed_anchors;
    // Seeds that are not text. They name no function, but the content key covers them.
    std::vector<Json> other_seeds;
    std::optional<std::vector<std::string>> known_domains;
    std::optional<std::vector<std::string>> known_scenes;
};

// Optional traversal limits and highest level of expansion.
struct IntegralRange {
    enum class Climb { Function, Module, Domain, Scene, SceneAdjacent };

    // The value as the caller sent it. The report, the judge prompt and the content key all show
    // it verbatim, with unknown keys and in its own order.
    std::optional<Json> source;
    // Keep omitted keys distinct from supplied defaults in the prompt and cache input.
    std::optional<double> max_hops;
    std::optional<double> max_nodes;
    std::optional<double> budget_ms;
    std::optional<Climb> climb;
};

// Entry reference, contextual hints and range for one search.
struct IntegralQuery {
    struct Entry {
        std::string ref;
        IntegralScope scope;
    };

    Entry entry;
    std::optional<IntegralGraphHint> graph;
    std::optional<IntegralRange> range;
};

// A function reached by the search and the step that exposed it.
struct IntegralAnchor {
    enum class Via { Seed, Radius, Module, Domain, Scene };
    AnchorId id;
    std::string name;
    std::string file;
    std::size_t line = 0;
    Via via;
};

// A reached module with its selected anchors and optional cohesion score.
struct IntegralModule {
    std::string id;
    std::string label;
    std::vector<AnchorId> anchors;
    std::optional<double> cohesion;
    bool is_home = false;
};

// Direct or scene-adjacent domain with its selected anchors.
struct IntegralDomain {
    enum class Via { Direct, SceneAdjacent };
    std::string name;
    Via via;
    std::vector<AnchorId> anchors;
};

// Scene data preserving an explicit one-domain coincidence.
struct IntegralScene {
    std::string id;
    std::optional<std::string> label;
    std::vector<std::string> domains;
    std::optional<std::string> coincides_with_domain;
};

// Search evidence and termination details before scope judgement.
struct IntegralResult {
    enum class StopReason { Complete, MaxNodes, BudgetMs };
    IntegralQuery query;
    std::vector<AnchorId> seeds;
    std::vector<IntegralAnchor> anchors;
    std::vector<IntegralModule> modules;
    std::vector<IntegralDomain> domains;
    std::vector<IntegralScene> scenes;
    std::vector<SpecClause> spec_clauses;
    std::vector<Rule> rules;
    bool truncated = false;
    StopReason stop_reason = StopReason::Complete;
    double elapsed_ms = 0;
    std::string content_key;
};

// The judge's sufficient scope, retained evidence and optional direct answer.
struct ScopeDecision {
    enum class SufficientScope { Function, Domain, Scene, SceneAdjacent };
    SufficientScope sufficient_scope;
    std::vector<AnchorId> keep_anchors;
    std::vector<std::string> keep_domains;
    std::string reason;
    double confidence = 0;
    std::optional<std::string> answer;
};

// The retrieved bundle, any judgement and whether the cache supplied it.
struct IntegralReport {
    IntegralResult result;
    std::optional<ScopeDecision> decision;
    bool cached = false;
};

} // namespace anatomia::integral
