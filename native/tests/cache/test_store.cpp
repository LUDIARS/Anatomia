#include "../fs/test_tree.hpp"
#include "cache/embedding.hpp"
#include "cache/store.hpp"
#include "plugins/loader.hpp"
#include "reference.hpp"

#include <lapilli/test/check.hpp>
#include <lapilli/text.hpp>

#include <thread>

namespace anatomia::cache::test {
namespace {
using fs::test::TestTree;

LAPILLI_TEST("Node and native file stores read the same versioned keys and bytes") {
    const TestTree home;
    const auto dir = home.file(".anatomia/cache");
    const auto store = create_file_store(lapilli::fs::to_utf8(dir));
    LAPILLI_CHECK(!std::filesystem::exists(dir));
    const auto items = reference().at("stores").at("items");
    LAPILLI_CHECK_EQ(items.size(), 4U);
    for (const auto& item : items) {
        const auto parts = item.at("parts").get<std::vector<std::string>>();
        const auto key = versioned_key(parts[0], parts[1], parts[2]);
        LAPILLI_CHECK_EQ(key, item.at("key").get<std::string>());
        LAPILLI_CHECK(!store->get(key));
        const auto path = dir / (key + ".json");
        const auto bytes = item.at("bytes").get<std::string>();
        lapilli::fs::write_file(path, bytes);
        LAPILLI_CHECK_EQ(store->get(key).value(), item.at("read"));
        const lapilli::Json data = {
            {"b", 2}, {"17", nullptr}, {"0", 0}, {"01", {false, 0.15, 1e-7}}};
        LAPILLI_CHECK(store->set(key, {{"parts", parts}, {"data", data}}));
        LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(path, lapilli::unlimited), bytes);
    }
}

LAPILLI_TEST(
    "file store lazily creates directories, replaces atomically and ignores corrupt reads") {
    const TestTree home;
    const auto dir = lapilli::fs::to_utf8(home.file("sub/cache"));
    const auto store = resolve_cache_store(
        {{"ANATOMIA_CACHE_DIR", " " + dir + " "}, {"ANATOMIA_CACHE_REDIS", " "}});
    LAPILLI_CHECK(store->set("k", 42));
    LAPILLI_CHECK(store->set("k", nullptr));
    LAPILLI_CHECK(create_file_store(dir)->get("k").value().is_null());
    home.write("sub/cache/k.json", "{");
    LAPILLI_CHECK(!store->get("k"));
    home.write("file");
    LAPILLI_CHECK(!create_file_store(lapilli::fs::to_utf8(home.file("file")))->set("not-a-dir", 1));
    LAPILLI_CHECK_EQ(describe_cache_backend({{"ANATOMIA_CACHE_DIR", " x "}}), "file( x )");
    LAPILLI_CHECK_EQ(describe_cache_backend({}), "memory");
    const lapilli::process::EnvList env = {{"ANATOMIA_CACHE_DIR", dir},
                                           {"ANATOMIA_CACHE_REDIS", " invalid "}};
    LAPILLI_CHECK_EQ(describe_cache_backend(env), "redis( invalid )");
    const auto redis = resolve_cache_store(env);
    LAPILLI_CHECK(redis->set("unused", 42));
    LAPILLI_CHECK(!redis->get("unused"));
    LAPILLI_CHECK(!std::filesystem::exists(home.file("sub/cache/unused.json")));
}

LAPILLI_TEST("concurrent writers leave a complete JSON value in memory and on disk") {
    const TestTree home;
    for (const auto& store : {resolve_cache_store({}), create_file_store(home.root())}) {
        std::atomic<bool> intact{true};
        const auto write = [&](int n) {
            for (int i = 0; i < 10; ++i) {
                if (!store->set("shared", {{"writer", n}, {"data", std::string(4000, 'x')}}))
                    intact = false;
                const auto read = store->get("shared");
                if (!read || !read->contains("writer") || !read->contains("data")) intact = false;
            }
        };
        std::jthread one(write, 1);
        std::jthread two(write, 2);
        one.join();
        two.join();
        LAPILLI_CHECK(intact.load());
    }
}

LAPILLI_TEST(
    "cached embedder preserves ordering, batches misses and reuses Node vectors by model") {
    const TestTree home;
    const auto store = create_file_store(home.root());
    auto batch = lapilli::Json::array();
    const auto embed =
        [&](std::span<const std::string> texts) -> Expected<Embeddings, std::string> {
        batch.push_back(std::vector<std::string>(texts.begin(), texts.end()));
        Embeddings results;
        for (const auto& text : texts)
            results.push_back({static_cast<double>(lapilli::text::js_length(text)), -0.125});
        return results;
    };
    const auto cached = create_cached_embedder(embed, store, "試験");
    const auto golden = reference().at("stores");
    auto outputs = lapilli::Json::array();
    for (const auto& texts : golden.at("inputs")) {
        const auto result = cached(texts.get<std::vector<std::string>>());
        LAPILLI_CHECK(result);
        outputs.push_back(*result);
    }
    LAPILLI_CHECK_EQ(outputs, golden.at("outputs"));
    LAPILLI_CHECK_EQ(batch, golden.at("batch"));
    for (const auto& vector : golden.at("vectors")) {
        LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(
                             home.file(vector.at("name").get<std::string>()), lapilli::unlimited),
                         vector.at("bytes").get<std::string>());
    }
    const std::vector<std::string> texts = {"a"};
    const auto changed = create_cached_embedder(embed, store, "other");
    LAPILLI_CHECK(changed(texts));
    LAPILLI_CHECK_EQ(batch.size(), golden.at("batch").size() + 1);
    EmbeddingContext context;
    LAPILLI_CHECK(context.shared_embedding_cache() == context.shared_embedding_cache());
}

LAPILLI_TEST("plugin directory resolution preserves literal spaces and normalizes relative paths") {
    LAPILLI_CHECK(!plugins::resolve_plugin_dir({}));
    LAPILLI_CHECK(!plugins::resolve_plugin_dir({{"ANATOMIA_PLUGIN_DIR", ""}}));
    const auto resolved = plugins::resolve_plugin_dir({{"ANATOMIA_PLUGIN_DIR", "./dir/../a b/"}});
    LAPILLI_CHECK_EQ(resolved.value(),
                     lapilli::fs::to_utf8(std::filesystem::current_path() / "a b"));
}
} // namespace
} // namespace anatomia::cache::test
