// @spec feature: PR 差分の一時レビュー（ephemeral PR diff review）
#include "branch/replay.hpp"
#include "core/analyze.hpp"
#include "review/pr_diff_json.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>

#include <string>
#include <utility>

namespace anatomia::review {
namespace {
constexpr std::string_view kProvisional = "provisional-";
constexpr std::size_t kHashLength = 24;

std::string report_text(const core::AnalysisContext& ctx, const PrDiffReviewOptions& options) {
    auto report = build_pr_diff_review(ctx, options);
    if (!report) return report.error().message;
    report->generated_at = report->diff.generated_at = "<TIME>";
    auto text = lapilli::json::stringify(to_json(*report), 1);
    branch::test::replace(text, ctx.repo_path, "<ROOT>");
    for (auto at = text.find(kProvisional); at != std::string::npos;
         at = text.find(kProvisional, at + 1))
        text.replace(at + kProvisional.size(), kHashLength, "<HASH>");
    return text;
}

constexpr auto kContract =
    "The report that Revisor reads matches Node on every replayed branch, in both gate modes";
LAPILLI_TEST(kContract) {
    const auto golden = lapilli::json::parse(
        lapilli::fs::read_file_or_throw("09/review-branch.json", lapilli::unlimited));
    const auto& cases = golden.at("cases");
    LAPILLI_CHECK_EQ(cases.size(), 8U);
    for (std::size_t i = 0; i < cases.size(); ++i) {
        const fs::test::TestTree tree;
        core::AnalyzeOptions quiet;
        quiet.quiet = true;
        const auto ctx = core::analyze(branch::test::replay(tree, golden, i), quiet);
        LAPILLI_CHECK(ctx.has_value());
        PrDiffReviewOptions options;
        if (cases.at(i).contains("base")) options.base = cases.at(i).at("base").get<std::string>();
        const auto& expected = cases.at(i).at("pr");
        options.dual_layer_mode = DualLayerGateMode::Advisory;
        LAPILLI_CHECK_EQ(report_text(*ctx, options), lapilli::json::stringify(expected.at(0), 1));
        options.dual_layer_mode = DualLayerGateMode::Enforced;
        LAPILLI_CHECK_EQ(report_text(*ctx, options), lapilli::json::stringify(expected.at(1), 1));
    }
}
} // namespace
} // namespace anatomia::review
