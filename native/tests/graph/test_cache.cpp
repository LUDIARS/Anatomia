#include "graph/cache.hpp"
#include "support.hpp"

#include <algorithm>
#include <type_traits>

namespace anatomia::graph {
namespace {
using Options = core::AnalyzeOptions;
static_assert(std::is_same_v<decltype(Options::graph_cache), std::shared_ptr<GraphCache>>);
static_assert(
    std::is_same_v<decltype(Options::detection_cache), std::shared_ptr<cache::ICacheStore>>);
static_assert(
    std::is_same_v<decltype(Options::spec_link_cache), std::shared_ptr<cache::ICacheStore>>);
static_assert(
    std::is_same_v<decltype(Options::transcript), std::shared_ptr<cache::ICacheTranscript>>);

void keys(std::vector<FileNode> files, const std::string& root, const std::string& content,
          const std::string& key) {
    LAPILLI_CHECK_EQ(files_content_key(files, root).value(), content);
    LAPILLI_CHECK_EQ(graph_cache_key(files, root).value(), key);
    std::ranges::reverse(files);
    LAPILLI_CHECK_EQ(graph_cache_key(files, root).value(), key);
    files.front().path += ".renamed";
    LAPILLI_CHECK(graph_cache_key(files, root).value() != key);
}

constexpr auto kKeys = "UTF-16 stamp order, drive, share, checkout and Node graph cache v6 keys";
LAPILLI_TEST(kKeys) {
    const auto data = cases::oracle();
    for (const std::string name : {"market", "recovery", "sample"}) {
        auto ctx = cases::context(data, name);
        const auto& expected = data.at(name);
        keys(std::move(ctx.files), ctx.repo_path, expected.at("content").get<std::string>(),
             expected.at("key").get<std::string>());
    }
    for (const auto& row : data.at("keys")) {
        std::vector<FileNode> files;
        for (const auto& entry : row.at(1)) {
            FileNode file;
            file.path = entry.at("path").get<std::string>();
            file.hash = entry.at("hash").get<std::string>();
            if (entry.contains("contentHash"))
                file.content_hash = entry.at("contentHash").get<std::string>();
            files.push_back(std::move(file));
        }
        keys(std::move(files), row.at(0).get<std::string>(), row.at(2).get<std::string>(),
             row.at(3).get<std::string>());
    }
}
constexpr auto kReuse =
    "Warm snapshots share identity and source edits invalidate even with unchanged Merkle hash";
LAPILLI_TEST(kReuse) {
    auto ctx = cases::context(cases::oracle(), "market");
    Options options;
    options.graph_cache = std::make_shared<GraphCache>();
    const auto run = [&]() {
        return cached_graph(ctx.files, ctx.repo_path, options.graph_cache.get()).value();
    };
    const auto cold = run();
    const auto warm = run();
    LAPILLI_CHECK(&cold.raw() == &warm.raw());
    auto copied = warm;
    const auto next = std::move(copied);
    LAPILLI_CHECK(&warm.raw() == &next.raw());
    InMemoryCodeGraph assigned;
    auto source = next;
    assigned = std::move(source);
    LAPILLI_CHECK(&assigned.raw() == &warm.raw());
    const auto uncached = cached_graph(ctx.files, ctx.repo_path).value();
    const auto fresh = cached_graph(ctx.files, ctx.repo_path).value();
    LAPILLI_CHECK(&uncached.raw() != &fresh.raw());
    auto& first = ctx.files.front();
    LAPILLI_CHECK(first.content_hash.has_value());
    first.hash = "different Merkle";
    const auto unchanged = run();
    LAPILLI_CHECK(&cold.raw() == &unchanged.raw());
    first.content_hash = "different source";
    const auto edited = run();
    LAPILLI_CHECK(&cold.raw() != &edited.raw());
}

constexpr auto kRelocate =
    "A checkout change or a reference-only move localizes a hit without mutating the cached data";
LAPILLI_TEST(kRelocate) {
    auto ctx = cases::context(cases::oracle(), "market");
    GraphCache cache;
    const auto key = graph_cache_key(ctx.files, ctx.repo_path).value();
    cache.set(key, ctx.graph);
    const auto& stored = ctx.graph.raw();
    const auto& first = stored.reference_evidence->front();
    auto files = ctx.files;
    for (auto& file : files) {
        if (file.path == first.file) {
            for (auto& ref : file.reference_syntax->references) ++ref.line;
        }
    }
    const auto moved = localize_cached_graph(ctx.graph, files).value();
    LAPILLI_CHECK(&moved.raw() != &stored);
    LAPILLI_CHECK_EQ(moved.raw().reference_evidence->front().line, first.line + 1);
    for (auto& file : ctx.files) {
        file.path = "another/" + file.path;
        for (auto& fn : file.functions) fn.source_range.file_path = file.path;
    }
    const auto root = "another/" + ctx.repo_path;
    LAPILLI_CHECK_EQ(graph_cache_key(ctx.files, root).value(), key);
    const auto local = cached_graph(ctx.files, root, &cache).value();
    LAPILLI_CHECK(&local.raw() != &stored);
    for (const auto& [id, node] : local.raw().nodes) {
        LAPILLI_CHECK_EQ(node.source_range.file_path,
                         "another/" + stored.nodes.get(id)->source_range.file_path);
    }
    LAPILLI_CHECK_EQ(local.raw().reference_evidence->front().file, "another/" + first.file);
    const auto retained = cache.get(key);
    LAPILLI_CHECK(retained && &retained->raw() == &stored);
    LAPILLI_CHECK(!cache.get("miss"));
}

constexpr auto kFailedBuild = "A failed graph build or localization leaves the cache unchanged";
LAPILLI_TEST(kFailedBuild) {
    std::vector<FileNode> files(1);
    files.front().path = "bad-\xff.ts";
    const auto key = graph_cache_key(files).value();
    GraphCache cache;
    const auto cold = cached_graph(files, "", &cache);
    LAPILLI_CHECK(!cold && cold.error() == GraphError::InvalidEncoding);
    LAPILLI_CHECK(!cache.get(key));
    const InMemoryCodeGraph snapshot;
    cache.set(key, snapshot);
    const auto warm = cached_graph(files, "", &cache);
    LAPILLI_CHECK(!warm && warm.error() == GraphError::InvalidEncoding);
    const auto retained = cache.get(key);
    LAPILLI_CHECK(retained && &retained->raw() == &snapshot.raw());
}
} // namespace
} // namespace anatomia::graph
