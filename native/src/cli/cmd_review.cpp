// @spec feature: 決定的コード構造レビュー
#include "cli/common_args.hpp"
#include "review/baseline.hpp"
#include "review/build.hpp"
#include "review/format.hpp"
#include "review/json.hpp"

namespace anatomia::cli {
namespace {
// Node lets the exception escape main(), so the message has no prefix.
Unexpected<Error> failed(const review::ReviewFailure& failure) {
    return Unexpected{Error{failure.message}};
}

Result render(const CommonArgs& args, const core::AnalysisContext& ctx) {
    auto report = review::build_review(ctx);
    if (!report) return failed(report.error());
    if (args.write_baseline && !args.write_baseline->empty()) {
        const auto saved = review::save_baseline(*args.write_baseline, *report);
        if (!saved) return failed(saved.error());
        return Output{"baseline written to " + *args.write_baseline};
    }
    if (args.baseline && !args.baseline->empty()) {
        const auto baseline = review::load_baseline(*args.baseline);
        if (!baseline) return failed(baseline.error());
        report = review::apply_baseline(*report, *baseline);
    }
    if (args.json) return json_output(review::to_json(*report));
    return Output{review::format_review(*report)};
}
} // namespace

Result cmd_review(Arguments argv) {
    const auto args = parse_common("review", argv);
    if (!args) return Unexpected{args.error()};
    return observed("review", {}, args->repo, args->project, [&] {
        return with_context(*args, [&](const auto& ctx) { return render(*args, ctx); });
    });
}

} // namespace anatomia::cli
