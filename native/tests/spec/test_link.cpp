#include "cache/store.hpp"
#include "spec/cache.hpp"
#include "spec/embed_cache.hpp"
#include "spec/explicit.hpp"
#include "spec/harden.hpp"
#include "spec/parse.hpp"
#include "spec/persist.hpp"
#include "spec/structural.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <filesystem>
namespace {
namespace spec = anatomia::spec;
using Strings = std::vector<std::string>;
constexpr auto kQueries =
    "match source annotations, unreadable sources, exported names and explicit ids";
LAPILLI_TEST(kQueries) {
    lapilli::fs::write_file(
        "sales.ts", "// @implements SPEC-order\n// @spec Order\nexport function invoice() {}");
    lapilli::fs::write_file("order.md", "# Order\n[id: SPEC-order] invoice sales.ts missing.ts");
    lapilli::fs::write_file("invalid.md", "---\ntype: bad\nx-anatomia: true\n---\nreject");
    const auto clauses = spec::parse_spec_files(Strings{"invalid.md", "order.md", "absent.md"});
    LAPILLI_CHECK(clauses && clauses->size() == 1);
    const auto explicit_links =
        spec::find_explicit_links(*clauses, Strings{"sales.ts", "missing.ts"});
    LAPILLI_CHECK(explicit_links && explicit_links->size() == 4);
    LAPILLI_CHECK_EQ(spec::merge_links(*explicit_links).size(), 2U);
    const auto structural = spec::find_structural_links(*clauses, Strings{"sales.ts", "none.h"});
    LAPILLI_CHECK(structural && structural->size() == 1 &&
                  structural->front().confidence == 0.4 + 0.4 * 0.5);
    LAPILLI_CHECK_EQ(spec::slugify("  A--b__ C!? "), "a-b-c");
}
constexpr auto kVectors =
    "batch client, per-text caching, zero-length vectors, threshold and model partition";
// The second lookup must reuse both batches while a new model must miss.
LAPILLI_TEST(kVectors) {
    auto parsed = spec::parse_md_text("# Order\ncharge", "source");
    LAPILLI_CHECK(parsed && parsed->size() == 1);
    std::size_t calls = 0;
    const auto store = anatomia::cache::create_memory_store();
    auto embed = [&](std::span<const std::string> texts)
        -> anatomia::Expected<std::vector<std::vector<double>>, spec::SpecDiagnostic> {
        ++calls;
        std::vector<std::vector<double>> vectors;
        for (const auto& text : texts) vectors.push_back({text == "empty.cpp" ? 0.0 : 1.0, 0.0});
        return vectors;
    };
    LAPILLI_CHECK_EQ(calls, 0U);
    const auto client = spec::cached_embedding_client(embed, store, "first");
    const Strings files{"absent.cpp", "empty.cpp"};
    for (int i = 0; i < 2; ++i) {
        const auto links = spec::find_semantic_links(*parsed, files, client, 1);
        LAPILLI_CHECK(links && links->size() == 1 && links->front().from.value == "absent.cpp" &&
                      parsed->front().embedding.has_value());
    }
    LAPILLI_CHECK_EQ(calls, 2U);
    LAPILLI_CHECK(spec::find_semantic_links(*parsed, files,
                                            spec::cached_embedding_client(embed, store, "next")));
    LAPILLI_CHECK_EQ(calls, 4U);
}
constexpr auto kStorage =
    "persist only ratified pairs in en-US order and reject malformed artifacts";
LAPILLI_TEST(kStorage) {
    const auto path = spec::spec_links_path("links");
    lapilli::fs::write_file(path, "{}");
    LAPILLI_CHECK(!spec::load_ratified_links("links"));
    std::vector<anatomia::Link> links;
    for (const auto* id : {"z", "ä", "a"}) {
        anatomia::Link link;
        link.from.value = id;
        link.to = "clause";
        links.push_back(spec::ratify(link));
    }
    links.emplace_back();
    LAPILLI_CHECK(spec::save_ratified_links("links", links));
    const auto read = spec::load_ratified_links("links");
    LAPILLI_CHECK(read && read->size() == 3);
    LAPILLI_CHECK(read->front().from.value == "a" && read->at(1).from.value == "ä");
    LAPILLI_CHECK_EQ(spec::load_ratified_links("absent").value().size(), 0U);
}
constexpr auto kKeys =
    "raw source hash, parser scope and normalized slashes reproduce both Node keys";
LAPILLI_TEST(kKeys) {
    const auto oracle = lapilli::json::parse(lapilli::fs::read_file_or_throw("core.json", 100000));
    const std::vector<spec::SpecFileContent> specs{{"a\\b.md", "題"}};
    std::vector<anatomia::FileNode> files(1);
    files[0].path = "Z:/root/a.cpp";
    files[0].hash = "ast";
    files[0].content_hash = "source";
    LAPILLI_CHECK_EQ(spec::spec_link_content_key(specs, files, "model", "x\\y").value(),
                     oracle.at("content").get<std::string>());
    LAPILLI_CHECK_EQ(spec::spec_link_cache_key(specs, files, "model", "x\\y").value(),
                     oracle.at("cache").get<std::string>());
}
} // namespace
