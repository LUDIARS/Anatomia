#include "fs/git_ignore.hpp"
#include "fs/walk.hpp"
#include "test_tree.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/process.hpp>
#include <lapilli/test/check.hpp>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::fs::test {
namespace {

using Strings = std::vector<std::string>;

void git(const TestTree& tree, Strings command) {
    lapilli::process::Spec spec;
    spec.cwd = lapilli::fs::from_utf8(tree.root());
    spec.argv = std::move(command);
    const auto result = lapilli::process::run(spec);
    LAPILLI_CHECK(result.ok());
}

constexpr auto kGitRules =
    "Git reports anchored, globbed, nested and local rules, including ignored children of "
    "untracked directories";
LAPILLI_TEST(kGitRules) {
    TestTree tree;
    git(tree, {"git", "init", "-q", "--template="});
    tree.write(".gitignore", "/build\n*.log\ngenerated/\n");
    tree.write(".git/info/exclude", "local.ts\n");
    tree.write("nested/.gitignore", "autogen/\n");
    tree.write("keep.ts");
    git(tree, {"git", "add", "-f", "--", ".gitignore", "nested/.gitignore", "keep.ts"});
    tree.write("build/out.ts");
    tree.write("debug.log");
    tree.write("nested/autogen/g.ts");
    tree.write("fresh/generated/g.ts");
    tree.write("local.ts");
    tree.write("brand-new.ts");
    const auto ignored = list_git_ignored_paths(tree.root());
    LAPILLI_CHECK(ignored);
    LAPILLI_CHECK(ignored->dirs.has("build"));
    LAPILLI_CHECK(ignored->dirs.has("nested/autogen"));
    LAPILLI_CHECK(ignored->dirs.has("fresh/generated"));
    LAPILLI_CHECK(ignored->files.has("debug.log"));
    LAPILLI_CHECK(ignored->files.has("local.ts"));
    LAPILLI_CHECK(!ignored->files.has("keep.ts"));
    Strings warnings;
    const auto files =
        collect_project_files(tree.root(), {".ts", ".log"},
                              [&](std::string_view message) { warnings.emplace_back(message); });
    LAPILLI_CHECK_EQ(tree.relative(files), (Strings{"brand-new.ts", "keep.ts"}));
    LAPILLI_CHECK(warnings.empty());
}

constexpr auto kTrackedFiles = "a later ignore rule never hides a tracked file";
LAPILLI_TEST(kTrackedFiles) {
    TestTree tree;
    git(tree, {"git", "init", "-q", "--template="});
    tree.write("tracked.log");
    git(tree, {"git", "add", "-f", "--", "tracked.log"});
    tree.write(".gitignore", "*.log\n");
    tree.write("untracked.log");
    const auto policy =
        build_ignore_policy(tree.root(), [](std::string_view) { LAPILLI_CHECK(false); });
    LAPILLI_CHECK(policy.is_ignored("untracked.log", false));
    LAPILLI_CHECK(!policy.is_ignored("untracked.log", true));
    LAPILLI_CHECK(!policy.is_ignored("tracked.log", false));
    const auto files =
        collect_files_by_ext(tree.root(), {".log"}, policy.exclude_dirs, policy.is_ignored);
    LAPILLI_CHECK_EQ(tree.relative(files), Strings{"tracked.log"});
}

constexpr auto kNoRepository =
    "no Git work tree means unavailable; bare names and built-ins are pruned quietly";
LAPILLI_TEST(kNoRepository) {
    TestTree tree;
    LAPILLI_CHECK(!list_git_ignored_paths(tree.root()));
    const auto query = query_git_ignored_paths(tree.root());
    LAPILLI_CHECK(!query);
    LAPILLI_CHECK_EQ(query.error().kind, GitIgnoreFailureKind::Unavailable);
    LAPILLI_CHECK(scan_gitignore_dirs(tree.root()).dirs.empty());
    tree.write(".gitignore", "\uFEFFvendor/\r\n  out  \n!keep.ts\n# comment\n");
    tree.write("vendor/v.ts");
    tree.write("nested/out/x.ts");
    tree.write("node_modules/pkg/index.ts");
    tree.write("keep.ts");
    Strings warnings;
    const auto files = collect_project_files(
        tree.root(), {".ts"}, [&](std::string_view message) { warnings.emplace_back(message); });
    LAPILLI_CHECK_EQ(tree.relative(files), Strings{"keep.ts"});
    LAPILLI_CHECK(warnings.empty());
}

constexpr auto kFallbackOrder =
    "the fallback preserves unsupported rules in input order, including duplicates";
LAPILLI_TEST(kFallbackOrder) {
    TestTree tree;
    tree.write(".gitignore",
               "/build*/\n/.deps/\n/runtime/\nout/\n*.onnx\n# comment\n"
               "nested/name\n?abc\n[ab]\nout\n*.onnx\n");
    const auto scan = scan_gitignore_dirs(tree.root());
    LAPILLI_CHECK_EQ(scan.dirs.values(), Strings{"out"});
    LAPILLI_CHECK_EQ(scan.skipped, (Strings{"/build*/", "/.deps/", "/runtime/", "*.onnx",
                                            "nested/name", "?abc", "[ab]", "*.onnx"}));
}

constexpr auto kRefusedQuery = "a refused Git query warns even when no rules are lost";
LAPILLI_TEST(kRefusedQuery) {
    TestTree tree;
    git(tree, {"git", "init", "-q", "--template="});
    tree.write(".git/config", "[core\n");
    const auto query = query_git_ignored_paths(tree.root());
    LAPILLI_CHECK(!query);
    LAPILLI_CHECK_EQ(query.error().kind, GitIgnoreFailureKind::Refused);
    LAPILLI_CHECK(!query.error().message.empty());
    LAPILLI_CHECK(!list_git_ignored_paths(tree.root()));
    Strings warnings;
    const auto policy = build_ignore_policy(
        tree.root(), [&](std::string_view message) { warnings.emplace_back(message); });
    LAPILLI_CHECK(!policy.is_ignored("keep.ts", false));
    LAPILLI_CHECK_EQ(warnings.size(), 1U);
    LAPILLI_CHECK(warnings.front().contains("git refused to report ignored paths"));
    LAPILLI_CHECK(!warnings.front().contains("rule(s)"));
}

constexpr auto kSafeWarning =
    "lossy fallback warns once with a sanitized basename, no path or rule disclosure";
LAPILLI_TEST(kSafeWarning) {
    TestTree tree;
    const std::string project = "project\u2028forged-warning\u2029\u200B";
    tree.write(project + "/.gitignore", "/vendor/\n");
    tree.write(project + "/vendor/v.ts");
    tree.write(project + "/keep.ts");
    Strings warnings;
    const auto root = lapilli::fs::to_utf8(tree.file(project));
    const auto files = collect_project_files(
        root, {".ts"}, [&](std::string_view message) { warnings.emplace_back(message); });
    LAPILLI_CHECK_EQ(tree.relative(files),
                     (Strings{project + "/keep.ts", project + "/vendor/v.ts"}));
    LAPILLI_CHECK_EQ(warnings.size(), 1U);
    LAPILLI_CHECK_EQ(warnings.front(),
                     "[anatomia/fs] project?forged-warning??: git could not report ignored paths. "
                     "Falling back to the root .gitignore reader. 1 rule(s) cannot be expressed by "
                     "the fallback and will NOT be excluded.");
}

} // namespace
} // namespace anatomia::fs::test
