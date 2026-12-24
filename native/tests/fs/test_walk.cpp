#include "fs/walk.hpp"
#include "test_tree.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::fs::test {
namespace {

using Files = std::vector<std::string>;

constexpr auto kExtensionFilter =
    "walk filters recursively by lower-case extension without treating dotfiles as extensions";
LAPILLI_TEST(kExtensionFilter) {
    TestTree tree;
    tree.write("a.ts");
    tree.write("sub/b.cpp");
    tree.write("sub/deep/c.TS");
    tree.write("readme.md");
    tree.write(".ts");
    const auto files = collect_files_by_ext(tree.root(), {".ts", ".cpp"});
    LAPILLI_CHECK_EQ(tree.relative(files), (Files{"a.ts", "sub/b.cpp", "sub/deep/c.TS"}));
    LAPILLI_CHECK(collect_files_by_ext(lapilli::fs::to_utf8(tree.file("absent")), {".ts"}).empty());
}

constexpr auto kDirectoryFilter = "walk prunes built-ins and allows a replacement exclusion set";
LAPILLI_TEST(kDirectoryFilter) {
    TestTree tree;
    tree.write("keep.ts");
    tree.write("node_modules/pkg/index.ts");
    tree.write("dist/out.ts");
    tree.write(".git/hooks/x.ts");
    tree.write(".anatomia/cache.ts");
    LAPILLI_CHECK_EQ(tree.relative(collect_files_by_ext(tree.root(), {".ts"})), Files{"keep.ts"});
    tree.write("vendor/v.ts");
    const auto custom =
        collect_files_by_ext(tree.root(), {".ts"}, {"vendor", "node_modules", ".anatomia", ".git"});
    LAPILLI_CHECK_EQ(tree.relative(custom), (Files{"dist/out.ts", "keep.ts"}));
}

constexpr auto kCheckouts =
    "walk skips separate checkouts, keeps submodules and walks a worktree root";
LAPILLI_TEST(kCheckouts) {
    TestTree tree;
    tree.write(".git", "gitdir: E:/repo/.git/worktrees/root\n");
    tree.write("src/keep.ts");
    tree.write(".wt-task/.git", "gitdir: E:/repo/.git/worktrees/wt-task\n");
    tree.write(".wt-task/src/copy.ts");
    tree.write("win-wt/.git", "gitdir: C:\\repo\\.git\\worktrees\\win-wt\r\n");
    tree.write("win-wt/copy.ts");
    tree.write("other/.git", "metadata\u2028gitdir:\t../.git/worktrees/other\r\n");
    tree.write("other/copy.ts");
    tree.write("vendor-clone/.git/HEAD", "ref: refs/heads/main\n");
    tree.write("vendor-clone/lib.ts");
    tree.write("lib/sub/.git", "gitdir: ../../.git/modules/lib/sub\n");
    tree.write("lib/sub/module.ts");
    tree.write("unrecognized/.git", "unrecognized marker\n");
    tree.write("unrecognized/keep.ts");
    const auto files = collect_files_by_ext(tree.root(), {".ts"});
    LAPILLI_CHECK_EQ(tree.relative(files),
                     (Files{"lib/sub/module.ts", "src/keep.ts", "unrecognized/keep.ts"}));
}

constexpr auto kPredicatePaths =
    "predicate sees root-relative paths and never sees descendants of a pruned directory";
LAPILLI_TEST(kPredicatePaths) {
    TestTree tree;
    tree.write("a/skip/file.ts");
    tree.write("a/keep/file.ts");
    tree.write("a/keep/skip.ts");
    Files visited;
    const auto files =
        collect_files_by_ext(tree.root(), {".ts"}, {}, [&](std::string_view path, bool directory) {
            visited.emplace_back(path);
            return directory ? path == "a/skip" : path == "a/keep/skip.ts";
        });
    LAPILLI_CHECK_EQ(tree.relative(files), Files{"a/keep/file.ts"});
    LAPILLI_CHECK_EQ(visited.size(), 5U);
}

constexpr auto kScandirOrder =
    "Unix scandir uses byte order, a LIFO stack and skips symbolic links";
LAPILLI_TEST(kScandirOrder) {
    if constexpr (std::filesystem::path::preferred_separator == '/') {
        TestTree tree;
        tree.write("z/b.ts");
        tree.write("a/c.ts");
        tree.write("d.ts");
        tree.write("\uE000.ts");
        tree.write("\U00010000.ts");
        std::filesystem::create_symlink(tree.file("d.ts"), tree.file("link.ts"));
        std::filesystem::create_directory_symlink(tree.file("z"), tree.file("z/cycle"));
        auto files = collect_files_by_ext(tree.root(), {".ts"});
        for (auto& file : files) file = to_repo_relative(file, tree.root());
        LAPILLI_CHECK_EQ(files, (Files{"d.ts", "\uE000.ts", "\U00010000.ts", "z/b.ts", "a/c.ts"}));
    }
}

} // namespace
} // namespace anatomia::fs::test
