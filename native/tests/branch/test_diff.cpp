// @spec feature: ブランチ差分解析（branch diff）
#include "branch/diff.hpp"
#include "branch/git.hpp"
#include "branch/json.hpp"
#include "core/analyze.hpp"
#include "fs/test_tree.hpp"

#include <lapilli/json.hpp>
#include <lapilli/process.hpp>

#include <string>
#include <vector>

namespace anatomia::branch {
namespace {
using fs::test::TestTree;
constexpr std::size_t kIsoLength = 24;

void replace(std::string& text, std::string_view from, std::string_view to) {
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
}

void replay(const TestTree& tree, const Json& steps, const Json& env) {
    for (const auto& step : steps) {
        if (step.contains("write"))
            for (const auto& [name, bytes] : step.at("write").items())
                tree.write(name, bytes.get<std::string>());
        if (step.contains("remove"))
            LAPILLI_CHECK(std::filesystem::remove(tree.file(step.at("remove").get<std::string>())));
        if (!step.contains("git")) continue;
        lapilli::process::Spec spec;
        spec.argv = {"git"};
        for (const auto& word : step.at("git")) spec.argv.push_back(word.get<std::string>());
        spec.cwd = tree.file(".");
        for (const auto& [key, value] : env.items())
            spec.env.emplace_back(key, value.get<std::string>());
        const auto result = lapilli::process::run(spec);
        LAPILLI_CHECK_EQ(result.err, std::string{});
        LAPILLI_CHECK(result.ok());
    }
}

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

Json observed(const TestTree& tree, const Json& sample) {
    const auto root = tree.root();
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
        {"nested", roots_json(lapilli::fs::to_utf8(tree.file("src")))},
        {"absent", roots_json(lapilli::fs::to_utf8(tree.file("absent")))},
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
    LAPILLI_CHECK_EQ(golden.at("cases").size(), 7U);
    for (const auto& sample : golden.at("cases")) {
        const TestTree tree;
        replay(tree, sample.at("steps"), golden.at("env"));
        auto text = lapilli::json::stringify(observed(tree, sample), 1);
        replace(text, tree.root(), "<ROOT>");
        LAPILLI_CHECK_EQ(text, lapilli::json::stringify(sample.at("expected"), 1));
    }
}
} // namespace
} // namespace anatomia::branch
