// @spec feature: ブランチ差分解析（branch diff）
#include "branch/diff.hpp"
#include "branch/git.hpp"
#include "branch/json.hpp"
#include "branch/replay.hpp"
#include "core/analyze.hpp"

#include <lapilli/json.hpp>

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace anatomia::branch {
namespace {
using fs::test::TestTree;
constexpr std::size_t kIsoLength = 24;

template <class T>
T value_of(const BranchResult<T>& result) {
    LAPILLI_CHECK(result.has_value());
    return *result;
}

Json nullable(const std::optional<std::string>& value) {
    return value ? Json(*value) : Json(nullptr);
}

Json roots_json(const std::string& path) {
    const auto roots = value_of(resolve_repo_roots(path));
    if (!roots) return nullptr;
    return {{"worktree", roots->worktree}, {"main", roots->main}};
}

Json observed(const std::string& root, const Json& sample) {
    core::AnalyzeOptions options;
    options.quiet = true;
    const auto ctx = core::analyze(root, options);
    LAPILLI_CHECK(ctx.has_value());
    std::optional<std::string> requested;
    if (sample.contains("base")) requested = sample.at("base").get<std::string>();
    auto diff = value_of(compute_branch_diff(*ctx, {.base = requested}));
    LAPILLI_CHECK_EQ(diff.generated_at.size(), kIsoLength);
    LAPILLI_CHECK(diff.generated_at.ends_with('Z'));
    diff.generated_at = "<TIME>";

    const auto base = value_of(resolve_base(root, requested));
    const auto from = base ? base->merge_base : "HEAD";
    std::vector<std::string> many;
    for (int i = 0; i < 700; ++i)
        many.push_back(i % 350 ? "missing/" + std::to_string(i) : "src/a.ts");
    return {
        {"diff", to_json(diff)},
        {"current", nullable(value_of(current_branch(root)))},
        {"candidates", value_of(list_branches(root))},
        {"base", base ? Json{{"ref", base->ref}, {"mergeBase", base->merge_base}} : Json()},
        {"roots", roots_json(root)},
        {"nested", roots_json(root + "/src")},
        {"absent", roots_json(root + "/absent")},
        {"paths", value_of(changed_files(root, from))},
        {"all", nullable(value_of(branch_diff_text(root, from)))},
        {"some",
         nullable(value_of(branch_diff_text(root, from, std::vector<std::string>{"src/a.ts"})))},
        {"many", nullable(value_of(branch_diff_text(root, from, many)))},
        {"file", nullable(value_of(file_at_ref(root, from, "src/m.hpp")))}};
}

constexpr auto kRepositories =
    "Diffs, base selection, branch lists and patches match Node on replayed repositories";
LAPILLI_TEST(kRepositories) {
    const auto golden = lapilli::json::parse(
        lapilli::fs::read_file_or_throw("09/review-branch.json", lapilli::unlimited));
    LAPILLI_CHECK_EQ(golden.at("cases").size(), 8U);
    for (std::size_t i = 0; i < golden.at("cases").size(); ++i) {
        const auto& sample = golden.at("cases").at(i);
        const TestTree tree;
        const auto root = test::replay(tree, golden, i);
        auto actual = observed(root, sample);
#ifdef _WIN32
        // Git reports the canonical checkout even if the temporary root used a short alias.
        const auto canonical =
            lapilli::fs::to_posix(std::filesystem::canonical(lapilli::fs::from_utf8(root)));
        for (const auto* field : {"roots", "nested"}) {
            auto expected = sample.at("expected").at(field);
            if (!expected.is_null()) {
                for (const auto* key : {"worktree", "main"}) {
                    auto path = expected.at(key).get<std::string>();
                    test::replace(path, "<ROOT>", canonical);
                    expected[key] = std::move(path);
                }
            }
            LAPILLI_CHECK_EQ(actual.at(field), expected);
            actual[field] = sample.at("expected").at(field);
        }
#endif
        auto text = lapilli::json::stringify(actual, 1);
        test::replace(text, root, "<ROOT>");
        LAPILLI_CHECK_EQ(text, lapilli::json::stringify(sample.at("expected"), 1));
    }
}
} // namespace
} // namespace anatomia::branch
