#include "dag/hash.hpp"
#include "fixture_paths.hpp"
#include "fs/repo_path.hpp"
#include "fs/source_extensions.hpp"
#include "fs/walk.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <string>
#include <vector>

namespace anatomia::fs::test {
namespace {

lapilli::Json reference() {
    const lapilli::json::JsonLimits limits;
    return lapilli::json::parse(lapilli::fs::read_file_or_throw("fs.json", limits.max_bytes),
                                limits);
}

constexpr auto kPathNormalization =
    "repo path separators, drive, UNC, case, traversal and synthetic identities match Node";
LAPILLI_TEST(kPathNormalization) {
    const auto golden = reference();
    LAPILLI_CHECK_EQ(golden.at("paths").size(), 38U);
    for (const auto& row : golden.at("paths")) {
        const auto path = row.at("path").get<std::string>();
        const auto root = row.at("root").get<std::string>();
        LAPILLI_CHECK_EQ(normalize_slashes(path), row.at("slashes").get<std::string>());
        LAPILLI_CHECK_EQ(to_repo_relative(path, root), row.at("relative").get<std::string>());
        const auto restored = from_repo_relative(path, root);
        LAPILLI_CHECK_EQ(restored.has_value(), row.contains("restored"));
        if (restored) {
            LAPILLI_CHECK_EQ(*restored, row.at("restored").get<std::string>());
        } else {
            LAPILLI_CHECK_EQ(restored.error(), row.at("error").get<std::string>());
        }
    }
}

LAPILLI_TEST("Fixture paths mask the root boundary without changing unrelated strings") {
    constexpr auto root = R"(C:\work\case)";
    LAPILLI_CHECK_EQ(fixture_path(R"(C:\work\case)", root, "<root>", true).value(), "<root>");
    LAPILLI_CHECK_EQ(fixture_path(R"(C:/work/case\a b, c.json)", root, "<root>", true).value(),
                     "<root>/a b, c.json");
    for (const auto* other : {R"(C:\work\case-other\file)", R"(C:\work\case other\file)",
                              R"(C:\work\case,other\file)", R"(error C:\work\case\file)"})
        LAPILLI_CHECK(!fixture_path(other, root, "<root>", true));
    LAPILLI_CHECK(!fixture_path(R"(/work/case\other)", "/work/case", "<root>", false));
    LAPILLI_CHECK_EQ(fixture_path(R"(/work/case/a\b)", "/work/case", "<root>", false).value(),
                     R"(<root>/a\b)");
}

constexpr auto kCheckoutIdentity =
    "checkout-independent file identities reproduce Node anchors and single-file stamps";
LAPILLI_TEST(kCheckoutIdentity) {
    const auto golden = reference();
    const auto& checkouts = golden.at("checkouts");
    LAPILLI_CHECK_EQ(checkouts.size(), 2U);
    for (const auto& row : checkouts) {
        const auto path = row.at("path").get<std::string>();
        const auto relative = to_repo_relative(path, row.at("root").get<std::string>());
        const auto anchors = dag::make_anchors(row.at("normalized").get<std::string>(),
                                               row.at("signature").get<std::string>(), relative);
        LAPILLI_CHECK(anchors);
        LAPILLI_CHECK_EQ(anchors->id, row.at("anchor").get<std::string>());
        // The one-file input to graph/cache.ts filesContentKey needs no ordering or joining.
        const auto stamp = '\0' + row.at("contentHash").get<std::string>();
        const auto relative_key = dag::sha256_hex(relative + stamp);
        const auto absolute_key = dag::sha256_hex(path + stamp);
        LAPILLI_CHECK(relative_key && absolute_key);
        LAPILLI_CHECK_EQ(*relative_key, row.at("relativeKey").get<std::string>());
        LAPILLI_CHECK_EQ(*absolute_key, row.at("absoluteKey").get<std::string>());
    }
    LAPILLI_CHECK_EQ(checkouts.at(0).at("anchor"), checkouts.at(1).at("anchor"));
    LAPILLI_CHECK_EQ(checkouts.at(0).at("relativeKey"), checkouts.at(1).at("relativeKey"));
    LAPILLI_CHECK(checkouts.at(0).at("absoluteKey") != checkouts.at(1).at("absoluteKey"));
}

constexpr auto kSourceSets =
    "source and directory sets preserve Node membership and insertion order";
LAPILLI_TEST(kSourceSets) {
    const auto golden = reference();
    const auto& sets = golden.at("extensions");
    LAPILLI_CHECK_EQ(cpp_source_exts().values(), sets.at("cpp").get<std::vector<std::string>>());
    LAPILLI_CHECK_EQ(ts_family_exts().values(), sets.at("ts").get<std::vector<std::string>>());
    LAPILLI_CHECK_EQ(analyzed_source_exts().values(),
                     sets.at("analyzed").get<std::vector<std::string>>());
    LAPILLI_CHECK_EQ(profile_source_exts().values(),
                     sets.at("profile").get<std::vector<std::string>>());
    LAPILLI_CHECK_EQ(fingerprint_source_exts().values(),
                     sets.at("fingerprint").get<std::vector<std::string>>());
    LAPILLI_CHECK_EQ(exclude_dirs().values(),
                     golden.at("excludeDirs").get<std::vector<std::string>>());
}

} // namespace
} // namespace anatomia::fs::test
