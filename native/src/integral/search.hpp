#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "integral/scene.hpp"
#include "integral/types.hpp"

#include <span>
#include <string>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::graph {
struct CodeGraphQuery;
} // namespace anatomia::graph
namespace anatomia::domains {
struct DetectionResult;
} // namespace anatomia::domains
namespace anatomia::modules {
struct ModuleEvaluation;
} // namespace anatomia::modules

namespace anatomia::integral {

// Synchronous read-only projection. The caller owns the graph and all supplied collections.
struct IntegralContext {
    const graph::CodeGraphQuery& graph;
    const std::vector<domains::DetectionResult>* domains = nullptr;
    const std::vector<FunctionNode>* functions = nullptr;
    const std::vector<SpecClause>* spec_clauses = nullptr;
    const std::vector<Link>* links = nullptr;
    const std::vector<Rule>* rules = nullptr;
};

// Borrow the phases that the search reads. The analysis has to outlive the view.
[[nodiscard]] IntegralContext context_of(const core::AnalysisContext& analysis
                                         [[clang::lifetimebound]]);
// Range is the ordered JS value that is hashed together with sorted seeds. Seeds which are not
// text sort by their String() value.
[[nodiscard]] Expected<std::string, IntegralError> integral_content_key(
    std::span<const AnchorId> seeds, const Json& range,
    std::span<const Json> others = std::span<const Json>{});
// Expand from resolved anchors within the supplied range and scene model.
[[nodiscard]] Expected<IntegralResult, IntegralError> integral_search(
    const IntegralContext& ctx, const IntegralQuery& query, const SceneModel& scenes = SceneModel{},
    const modules::ModuleEvaluation* module_eval = nullptr);

} // namespace anatomia::integral
