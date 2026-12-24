#include "cache/redis_store.hpp"

#include <lapilli/test/check.hpp>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::cache {
namespace {

// Thread-safety: thread-compatible, used by one test thread.
class FakeRedis final : public RedisLike {
public:
    [[nodiscard]] RedisRead get(std::string_view key) noexcept override {
        if (unavailable) return Unexpected(std::string("ECONNREFUSED"));
        const auto item = values.find(std::string(key));
        if (item == values.end()) return std::optional<std::string>{};
        return std::optional<std::string>{item->second};
    }

    [[nodiscard]] RedisWrite set(std::string_view key, std::string_view value,
                                 std::optional<double> ttl_seconds) noexcept override {
        if (unavailable) return Unexpected(std::string("ECONNREFUSED"));
        values.insert_or_assign(std::string(key), std::string(value));
        ttl = ttl_seconds;
        return true;
    }

    bool unavailable = false;
    std::map<std::string, std::string> values;
    std::optional<double> ttl;
};

constexpr auto kJsonRoundTrip = "RedisStore round trips JSON using only the injected client";
LAPILLI_TEST(kJsonRoundTrip) {
    const auto client = std::make_shared<FakeRedis>();
    const auto store = create_redis_store({.url = "ignored", .client = client});
    const lapilli::Json value = {{"n", 7}, {"s", "card"}};
    LAPILLI_CHECK(store->set("k1", value));
    LAPILLI_CHECK_EQ(store->get("k1"), std::optional(value));
    LAPILLI_CHECK_EQ(client->values.at("anatomia:k1"), R"({"n":7,"s":"card"})");
    LAPILLI_CHECK(!client->ttl);
}

constexpr auto kCachedNull = "RedisStore distinguishes a missing key from cached JSON null";
LAPILLI_TEST(kCachedNull) {
    const auto client = std::make_shared<FakeRedis>();
    const auto store = create_redis_store({.client = client});
    LAPILLI_CHECK(!store->get("nope"));
    LAPILLI_CHECK(store->set("present", nullptr));
    const auto present = store->get("present");
    LAPILLI_CHECK(present && present->is_null());
}

constexpr auto kRedisKeys =
    "RedisStore namespaces keys, orders index keys and forwards positive EX only";
LAPILLI_TEST(kRedisKeys) {
    const auto client = std::make_shared<FakeRedis>();
    const auto store =
        create_redis_store({.prefix = "anatomia:card:", .ttl_seconds = 120, .client = client});
    LAPILLI_CHECK(store->set("abc", 42));
    LAPILLI_CHECK_EQ(client->values.size(), 1U);
    LAPILLI_CHECK_EQ(client->values.at("anatomia:card:abc"), "42");
    LAPILLI_CHECK_EQ(client->ttl, 120);

    const auto plain = create_redis_store({.prefix = "", .ttl_seconds = -1, .client = client});
    LAPILLI_CHECK(plain->set("key", {{"s", 0}, {"2", 2}, {"1", 1}}));
    LAPILLI_CHECK_EQ(client->values.at("key"), R"({"1":1,"2":2,"s":0})");
    LAPILLI_CHECK(!client->ttl);
}

constexpr auto kFailedCommands =
    "RedisStore ignores failed operations and unavailable configuration";
LAPILLI_TEST(kFailedCommands) {
    const auto client = std::make_shared<FakeRedis>();
    client->unavailable = true;
    const auto store = create_redis_store({.client = client});
    LAPILLI_CHECK(!store->get("k"));
    const auto ignored = store->set("k", 1);
    LAPILLI_CHECK(ignored && *ignored);
    LAPILLI_CHECK(client->values.empty());

    const auto absent = create_redis_store({.url = "invalid url"});
    LAPILLI_CHECK(!absent->get("k"));
    LAPILLI_CHECK(absent->set("k", 1));
}

constexpr auto kCorruptJson = "RedisStore corrupt JSON is a miss";
LAPILLI_TEST(kCorruptJson) {
    const auto client = std::make_shared<FakeRedis>();
    client->values.emplace("anatomia:bad", "{ not json");
    client->values.emplace("anatomia:bom", "\xEF\xBB\xBF{}");
    const auto store = create_redis_store({.client = client});
    LAPILLI_CHECK(!store->get("bad"));
    LAPILLI_CHECK(!store->get("bom"));
}

constexpr auto kRedisEscapes =
    "RedisStore distinguishes literal NUL from an escaped character in a JSON string";
LAPILLI_TEST(kRedisEscapes) {
    const auto client = std::make_shared<FakeRedis>();
    client->values.emplace("anatomia:bad", std::string("{} ") + '\0');
    client->values.emplace("anatomia:extra", std::string("42") + '\0' + " trailing");
    client->values.emplace("anatomia:valid", R"({"01":3,"0":"\u0000","x":4,"1":2})");
    const auto store = create_redis_store({.client = client});
    LAPILLI_CHECK(!store->get("bad"));
    LAPILLI_CHECK(!store->get("extra"));
    const auto value = store->get("valid");
    LAPILLI_CHECK(value);
    LAPILLI_CHECK_EQ(lapilli::json::stringify(*value), R"({"0":"\u0000","1":2,"01":3,"x":4})");
}

constexpr auto kRedisStrings = "Redis preserves paired escapes, split units, key identity and TTL";
LAPILLI_TEST(kRedisStrings) {
    const auto client = std::make_shared<FakeRedis>();
    client->values.emplace(
        "anatomia:card",
        R"({"text":["\uDC00","\ud83C\uDf31","\\ud800","\"x\ud800"],"\uD800":1,"�":2})");
    const auto store = create_redis_store({.ttl_seconds = 120, .client = client});
    const auto value = store->get_value("card");
    LAPILLI_CHECK(value);
    LAPILLI_CHECK(!store->get("card"));
    const std::string expected =
        R"({"text":["\udc00","🌱","\\ud800","\"x\ud800"],"\ud800":1,"�":2})";
    LAPILLI_CHECK_EQ(value->stringify(), expected);
    LAPILLI_CHECK(store->set_value("copy", *value));
    LAPILLI_CHECK_EQ(client->values.at("anatomia:copy"), expected);
    LAPILLI_CHECK_EQ(client->ttl, 120);
    client->values.emplace("anatomia:invalid", "\"\xff\"");
    LAPILLI_CHECK(!store->get_value("invalid"));
    client->unavailable = true;
    LAPILLI_CHECK(!store->get_value("copy"));
    LAPILLI_CHECK(store->set_value("miss", *value));
    LAPILLI_CHECK(!client->values.contains("anatomia:miss"));
}

} // namespace
} // namespace anatomia::cache
