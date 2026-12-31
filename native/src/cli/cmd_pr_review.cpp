// @spec feature: PR 差分の一時レビュー（ephemeral PR diff review）
#include "cli/common_args.hpp"
#include "core/analyze.hpp"
#include "review/pr_diff.hpp"
#include "review/pr_diff_json.hpp"

namespace anatomia::cli {
namespace {
Result run(const CommonArgs& args) {
    // The report is temporary by contract, so it must never pass through the project cache.
    if (args.project && !args.project->empty())
        return Unexpected{
            Error{"pr-review is ephemeral and cannot use --project; pass --repo "
                  "<worktree> instead."}};
    const auto context = core::analyze(args.repo);
    if (!context) return Unexpected{Error{context.error().message}};
    const auto report = review::build_pr_diff_review(
        *context, {.base = args.base,
                   .dual_layer_mode = args.enforce_dual_layer_domain_gate
                                          ? review::DualLayerGateMode::Enforced
                                          : review::DualLayerGateMode::Advisory});
    if (!report) return Unexpected{Error{report.error().message}};
    const bool blocked = report->domain.dual_layer.blocking || report->spec.dual_layer.blocking;
    return json_output(review::to_json(*report), blocked ? 1 : 0);
}
} // namespace

Result cmd_pr_review(Arguments argv) {
    const auto args = parse_common("pr-review", argv);
    if (!args) return Unexpected{args.error()};
    return observed("pr-review", {}, args->repo, args->project, [&] { return run(*args); });
}

} // namespace anatomia::cli
