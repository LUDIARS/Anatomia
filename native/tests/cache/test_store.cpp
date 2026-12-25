#include "../fs/test_tree.hpp"
#include "cache/embedding.hpp"
#include "cache/json_order.hpp"
#include "cache/store.hpp"
#include "core/analyze.hpp"
#include "core/verdict.hpp"
#include "plugins/loader.hpp"
#include "reference.hpp"

#include <lapilli/test/check.hpp>
#include <lapilli/text.hpp>

#include <concepts>
#include <limits>
#include <thread>
#include <utility>

namespace anatomia::cache::test {
namespace {
using fs::test::TestTree;

static_assert(
    std::same_as<decltype(create_memory_store()), decltype(core::VerifyOptions::embedding_cache)>);
static_assert(std::same_as<decltype(create_file_store("")), std::shared_ptr<ICacheStore>>);

constexpr auto kNodeFileKeys = "Node and native file stores read the same versioned keys and bytes";
LAPILLI_TEST(kNodeFileKeys) {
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

constexpr auto kAtomicFileStore =
    "file store lazily creates directories, replaces atomically and ignores corrupt reads";
LAPILLI_TEST(kAtomicFileStore) {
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

constexpr auto kJsonOrder = "file reads require a complete JSON value and preserve JS object order";
LAPILLI_TEST(kJsonOrder) {
    const TestTree home;
    const auto store = create_file_store(home.root());
    home.write("damaged.json", std::string("null") + '\0' + "false");
    home.write("bom.json", "\xEF\xBB\xBF{}");
    LAPILLI_CHECK(!store->get("damaged"));
    LAPILLI_CHECK(!store->get("bom"));
    home.write("valid.json", R"({"x":[{"k":"a\u0000b","17":1,"2":2}],"x2":0,"x2":1})");
    const auto value = store->get("valid");
    LAPILLI_CHECK(value);
    LAPILLI_CHECK_EQ(lapilli::json::stringify(*value),
                     R"({"x":[{"2":2,"17":1,"k":"a\u0000b"}],"x2":1})");
}

constexpr auto kNestingLimit = "file reads keep the Lapilli JSON nesting budget";
LAPILLI_TEST(kNestingLimit) {
    const TestTree home;
    const auto store = create_file_store(home.root());
    const auto depth = lapilli::json::JsonLimits{}.max_depth;
    const auto nested = std::string(depth, '[') + "1" + std::string(depth, ']');
    home.write("limit.json", nested);
    home.write("over.json", "[" + nested + "]");
    LAPILLI_CHECK(store->get("limit"));
    LAPILLI_CHECK(!store->get("over"));
}

constexpr auto kSplitCard =
    "a Node card sliced halfway through an emoji remains a lossless file cache hit";
LAPILLI_TEST(kSplitCard) {
    const TestTree home;
    const auto store = create_file_store(home.root());
    const std::string prefix(279, 'a');
    const auto bytes = R"({"summary":")" + prefix + R"(\ud83c","complexity":"medium"})";
    home.write("card.json", bytes);
    const auto card = store->get_value("card");
    LAPILLI_CHECK(card);
    const auto summary = card->member(u"summary");
    LAPILLI_CHECK(summary);
    LAPILLI_CHECK_EQ(summary->text(), lapilli::text::to_utf16(prefix + "🌱").substr(0, 280));
    LAPILLI_CHECK_EQ(card->stringify(), bytes);
    static_assert(noexcept(std::declval<const CacheValue&>().as_json()));
    const auto normal = card->as_json();
    LAPILLI_CHECK(!normal && normal.error() == CacheError::NotUtf8);
    LAPILLI_CHECK(!store->get("card"));
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(home.file("card.json"), lapilli::unlimited),
                     bytes);
    LAPILLI_CHECK(store->set_value("copy", *card));
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(home.file("copy.json"), lapilli::unlimited),
                     bytes);
    const auto copy = store->get_value("copy");
    LAPILLI_CHECK(copy && copy->stringify() == bytes);
    home.write("blocked");
    LAPILLI_CHECK(
        !create_file_store(lapilli::fs::to_utf8(home.file("blocked")))->set_value("k", *card));
}

constexpr auto kUtf16Names =
    "UTF-16 names stay distinct from NUL, literal escapes and replacement characters";
LAPILLI_TEST(kUtf16Names) {
    const std::string source =
        R"({"\ud800":0,"\u0000d800":1,"\ufffd":2,"\\ud800":3,)"
        R"("\uD800":4,"3":"i","\udc00":["\u0000","\uD800\ud83c\uDf31\udfff"]})";
    const auto value = CacheValue::parse(source, {});
    LAPILLI_CHECK(value);
    const std::u16string high(1, static_cast<char16_t>(0xd800));
    const std::u16string low(1, static_cast<char16_t>(0xdc00));
    const std::u16string nul(1, u'\0');
    const std::vector<std::u16string> names{u"3", high, nul + u"d800", u"�", u"\\ud800", low};
    LAPILLI_CHECK_EQ(value->keys(), names);
    const auto number = value->member(high);
    LAPILLI_CHECK(number);
    const auto scalar = number->as_json();
    LAPILLI_CHECK(scalar && *scalar == 4);
    const auto list = value->member(low);
    LAPILLI_CHECK(list && !list->element(2));
    const auto first = list->element(0);
    LAPILLI_CHECK(first && first->text() == nul);
    const auto second = list->element(1);
    LAPILLI_CHECK(second && second->text() == high + u"🌱" + static_cast<char16_t>(0xdfff));
    LAPILLI_CHECK_EQ(
        value->stringify(),
        R"({"3":"i","\ud800":4,"\u0000d800":1,"�":2,"\\ud800":3,"\udc00":["\u0000","\ud800🌱\udfff"]})");
    const auto memory = create_memory_store();
    LAPILLI_CHECK(memory->set_value("k", *value));
    const auto copy = memory->get_value("k");
    LAPILLI_CHECK(copy && copy->keys() == names && copy->stringify() == value->stringify());
    LAPILLI_CHECK(memory->set("k", nullptr));
    const auto hit = memory->get_value("k");
    LAPILLI_CHECK(hit && hit->stringify() == "null");
    LAPILLI_CHECK(memory->set_value("other", *hit));
    LAPILLI_CHECK(memory->get("other").value().is_null());
}

constexpr auto kMemoryOrder =
    "ordinary and typed memory reads enumerate nested JS indices identically";
LAPILLI_TEST(kMemoryOrder) {
    const auto store = create_memory_store();
    const lapilli::Json input = {{"b", lapilli::Json::array({{{"q", 0}, {"17", 1}, {"2", 2}}})},
                                 {"17", 3},
                                 {"0", 4},
                                 {"01", 5}};
    const auto original = input;
    LAPILLI_CHECK(store->set("data", input));
    const auto ordinary = store->get("data");
    const auto typed = store->get_value("data");
    LAPILLI_CHECK(ordinary && typed);
    LAPILLI_CHECK_EQ(*ordinary, ordered_json(input));
    LAPILLI_CHECK_EQ(lapilli::json::stringify(*ordinary), typed->stringify());
    LAPILLI_CHECK_EQ(input, original);
    LAPILLI_CHECK(store->set_value("again", *typed));
    LAPILLI_CHECK_EQ(store->get("again"), ordinary);
}

constexpr auto kCacheErrors =
    "cache decoders distinguish invalid input, size and depth without throwing";
LAPILLI_TEST(kCacheErrors) {
    static_assert(noexcept(CacheValue::parse({}, {})));
    const lapilli::Json invalid = std::numeric_limits<double>::infinity();
    static_assert(noexcept(CacheValue::from_json(invalid)));
    const auto bad = CacheValue::from_json(invalid);
    LAPILLI_CHECK(!bad && bad.error() == CacheError::Invalid);
    const auto syntax = CacheValue::parse("{", {});
    LAPILLI_CHECK(!syntax && syntax.error() == CacheError::Invalid);
    const std::string bytes = R"(["\ud83c",[1]])";
    const auto size = CacheValue::parse(bytes, {.max_bytes = bytes.size() - 1});
    const auto count = CacheValue::parse(bytes, {.max_elements = 3});
    const auto depth = CacheValue::parse(bytes, {.max_depth = 1});
    LAPILLI_CHECK(!size && size.error() == CacheError::TooLarge);
    LAPILLI_CHECK(!count && count.error() == CacheError::TooLarge);
    LAPILLI_CHECK(!depth && depth.error() == CacheError::TooDeep);
}

constexpr auto kLosslessLimits =
    "lossless text does not relax JSON syntax, finite numbers or wire budgets";
LAPILLI_TEST(kLosslessLimits) {
    const std::string bytes = R"({"v":["\ud800"]})";
    LAPILLI_CHECK(
        CacheValue::parse(bytes, {.max_bytes = bytes.size(), .max_elements = 4, .max_depth = 2}));
    LAPILLI_CHECK(!CacheValue::parse(bytes, {.max_bytes = bytes.size() - 1}));
    LAPILLI_CHECK(!CacheValue::parse(bytes, {.max_depth = 1}));
    LAPILLI_CHECK(!CacheValue::parse(bytes, {.max_elements = 3}));
    LAPILLI_CHECK(!CacheValue::parse(R"({"v":"\ud800","bad":"\u12x4"})", {}));
    LAPILLI_CHECK(!CacheValue::parse(R"({"v":"\ud800","bad":1e400})", {}));
    LAPILLI_CHECK(!CacheValue::parse(R"({"v":"\ud800",})", {}));
    LAPILLI_CHECK(!CacheValue::parse(R"({"\ud800" :1,"\ufffd":2,"bad":"\q"})", {}));
    LAPILLI_CHECK(!CacheValue::parse(bytes + '\0', {}));
    LAPILLI_CHECK(!CacheValue::parse("\xEF\xBB\xBF" + bytes, {}));
    LAPILLI_CHECK(!CacheValue::parse(R"("\ud800)"
                                     "\xff"
                                     "\"",
                                     {}));
    const auto deep = std::string(256, '[') + R"("\udfff")" + std::string(256, ']');
    LAPILLI_CHECK(CacheValue::parse(deep, {}));
    LAPILLI_CHECK(!CacheValue::parse("[" + deep + "]", {}));
    const auto shadowed = CacheValue::parse(R"({"a":"\ud800","a":"ok"})", {});
    LAPILLI_CHECK(shadowed && shadowed->as_json() && shadowed->stringify() == R"({"a":"ok"})");
}

constexpr auto kInvalidWrites =
    "invalid writes cannot silently replace an existing value with JSON null";
LAPILLI_TEST(kInvalidWrites) {
    const TestTree home;
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const auto inf = std::numeric_limits<double>::infinity();
    auto nested = lapilli::Json(nullptr);
    for (std::size_t i = 0; i < 256; ++i) {
        auto parent = lapilli::Json::array();
        parent.push_back(std::move(nested));
        nested = std::move(parent);
    }
    LAPILLI_CHECK(CacheValue::from_json(nested));
    const auto too_deep = lapilli::Json::array({nested});
    for (const auto& store : {create_memory_store(), create_file_store(home.root())}) {
        LAPILLI_CHECK(store->set("valid", 42));
        LAPILLI_CHECK(!store->set("valid", nan));
        LAPILLI_CHECK(!store->set("valid", {{"nested", inf}}));
        LAPILLI_CHECK(!store->set("valid", std::string("\xff")));
        LAPILLI_CHECK(!store->set("valid", too_deep));
        LAPILLI_CHECK_EQ(store->get("valid").value(), 42);
    }
    const auto bytes = std::string(257, '[') + "0" + std::string(257, ']');
    LAPILLI_CHECK(!CacheValue::parse(bytes, {.max_depth = 300}));
}

constexpr auto kConcurrentWriters =
    "concurrent writers leave a complete JSON value in memory and on disk";
LAPILLI_TEST(kConcurrentWriters) {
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

constexpr auto kEmbeddingOrder =
    "cached embedder preserves ordering, batches misses and reuses Node vectors by model";
LAPILLI_TEST(kEmbeddingOrder) {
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

constexpr auto kPluginDirectory =
    "plugin directory resolution preserves literal spaces and normalizes relative paths";
LAPILLI_TEST(kPluginDirectory) {
    LAPILLI_CHECK(!plugins::resolve_plugin_dir({}));
    LAPILLI_CHECK(!plugins::resolve_plugin_dir({{"ANATOMIA_PLUGIN_DIR", ""}}));
    const auto resolved = plugins::resolve_plugin_dir({{"ANATOMIA_PLUGIN_DIR", "./dir/../a b/"}});
    LAPILLI_CHECK_EQ(resolved.value(),
                     lapilli::fs::to_utf8(std::filesystem::current_path() / "a b"));
}
} // namespace
} // namespace anatomia::cache::test
