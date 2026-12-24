// Domain: integral-search
#include "core/analyze.hpp"
#include "integral/agent.hpp"
#include "integral/cache.hpp"
#include "integral/resolve.hpp"
#include "integral/run.hpp"
#include "integral/scene.hpp"
#include "integral/search.hpp"
#include "integral/types.hpp"

#include <lapilli/test/check.hpp>

#include <type_traits>
#include <utility>

namespace anatomia::integral {

static_assert(std::is_same_v<core::DetectionResult, domains::DetectionResult>);
static_assert(std::is_same_v<decltype(core::AnalysisContext::domains),
                             std::optional<std::vector<domains::DetectionResult>>>);
static_assert(
    std::is_same_v<decltype(IntegralContext::domains), const std::vector<core::DetectionResult>*>);
static_assert(
    std::is_same_v<decltype(ResolveInputs::domains), const std::vector<core::DetectionResult>&>);
static_assert(std::is_convertible_v<const decltype(core::AnalysisContext::graph)&,
                                    decltype(IntegralContext::graph)>);
static_assert(std::is_same_v<decltype(resolve_seeds(std::declval<const IntegralQuery::Entry&>(),
                                                    std::declval<const ResolveInputs&>())),
                             Expected<std::vector<AnchorId>, IntegralError>>);
static_assert(std::is_same_v<decltype(integral_search(std::declval<const IntegralContext&>(),
                                                      std::declval<const IntegralQuery&>())),
                             Expected<IntegralResult, IntegralError>>);
static_assert(std::is_same_v<decltype(run_integral(std::declval<const IntegralContext&>(),
                                                   std::declval<const IntegralQuery&>())),
                             Expected<IntegralReport, IntegralError>>);
static_assert(
    std::is_same_v<decltype(create_integral_cache()), std::shared_ptr<cache::ICacheStore>>);
static_assert(noexcept(parse_scope_decision("", std::declval<const IntegralResult&>())));

constexpr auto kOptionalScope =
    "integral search distinguishes omitted limits, explicit zero and no judge";
LAPILLI_TEST(kOptionalScope) {
    IntegralReport report{};
    LAPILLI_CHECK(!report.result.query.range);
    report.result.query.range.emplace().max_hops = 0;
    const auto snapshot = report;
    LAPILLI_CHECK_EQ(snapshot.result.query.range->max_hops, 0);
    LAPILLI_CHECK(!snapshot.result.query.range->budget_ms);
    LAPILLI_CHECK(!snapshot.result.truncated);
    LAPILLI_CHECK(snapshot.result.stop_reason == IntegralResult::StopReason::Complete);
    LAPILLI_CHECK(!snapshot.decision);
    LAPILLI_CHECK(!snapshot.cached);
    const RunIntegralOptions opts{};
    LAPILLI_CHECK(!opts.llm);
    LAPILLI_CHECK(opts.cache == nullptr);
    LAPILLI_CHECK_EQ(kJudgePromptVersion, "2");
}

} // namespace anatomia::integral
