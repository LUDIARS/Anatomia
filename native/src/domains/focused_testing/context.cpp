#include "core/analyze.hpp"
#include "domains/focused_testing/focused_testing.hpp"
#include "domains/focused_testing/inputs.hpp"

namespace anatomia::domains::focused_testing {

Expected<FocusedTestingFacts, FocusedTestingDiagnostic> build_focused_testing_facts(
    const core::AnalysisContext& ctx, std::span<const DomainFocusPolicy> policies) {
    std::span<const DetectionResult> domains;
    if (ctx.domains) domains = *ctx.domains;
    return detail::evaluate({ctx.repo_path, ctx.files, ctx.functions, domains}, policies);
}

} // namespace anatomia::domains::focused_testing
