#include "cache/redis_store.hpp"
#include "cache/redis_text_store.hpp"

#include <lapilli/test/check.hpp>

#include <boost/asio.hpp>

#include <array>
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace anatomia::cache {
namespace {

namespace asio = boost::asio;
using Tcp = asio::ip::tcp;
using Error = boost::system::error_code;
using namespace std::chrono_literals;

struct Step {
    std::string request;
    // A missing response simulates a stuck command. Require EOF with no late command.
    std::optional<std::string> response;
};
using Session = std::vector<Step>;

// A test failure must not leave a server thread blocked waiting for the next command.
template <class Start, class Socket>
[[nodiscard]] bool transfer(asio::io_context& io, Socket& socket, Start start,
                            bool expect_eof = false) {
    bool matched = false;
    io.restart();
    const auto complete = [&](Error error, auto...) {
        matched = expect_eof ? error == asio::error::eof : !error;
    };
    start(complete);
    io.run_for(3s);
    if (!matched) {
        Error ignored;
        socket.close(ignored);
        io.restart();
        io.run();
        return false;
    }
    return true;
}

// Compare the exact command bytes before allowing the client to receive its reply.
[[nodiscard]] bool step_reply(asio::io_context& io, Tcp::socket& socket, const Step& step) {
    std::string actual(step.request.size(), '\0');
    if (!transfer(io, socket,
                  [&](auto done) { asio::async_read(socket, asio::buffer(actual), done); }) ||
        actual != step.request)
        return false;
    if (step.response) {
        return transfer(io, socket, [&](auto done) {
            asio::async_write(socket, asio::buffer(*step.response), done);
        });
    }
    std::array<char, 1> late{};
    return transfer(
        io, socket, [&](auto done) { socket.async_read_some(asio::buffer(late), done); }, true);
}

// Thread-safety: thread-compatible. The server owns io and listener until joined.
[[nodiscard]] bool serve(asio::io_context& io, Tcp::acceptor& listener,
                         const std::vector<Session>& sessions) {
    for (const auto& session : sessions) {
        Tcp::socket socket(io);
        if (!transfer(io, listener, [&](auto done) { listener.async_accept(socket, done); }))
            return false;
        for (const auto& step : session) {
            if (!step_reply(io, socket, step)) return false;
        }
    }
    return true;
}

// Only ever bind to a kernel-selected port on the IPv4 loopback address.
void exercise(const std::vector<Session>& sessions,
              const std::function<void(const std::string&)>& client) {
    asio::io_context io;
    Tcp::acceptor listener(io, {asio::ip::address_v4::loopback(), 0});
    const auto address = "127.0.0.1:" + std::to_string(listener.local_endpoint().port());
    bool matched = false;
    std::jthread server([&]() noexcept {
        try {
            matched = serve(io, listener, sessions);
        } catch (...) {
            matched = false;
        }
    });
    client(address);
    server.join();
    LAPILLI_CHECK(matched);
}

constexpr auto kResultSettings =
    "result Redis requires independent, valid configuration and does not expose credentials";
LAPILLI_TEST(kResultSettings) {
    const auto disabled = resolve_result_redis({{"ANATOMIA_CACHE_REDIS", "redis://card"}});
    LAPILLI_CHECK(disabled && !*disabled);
    const auto blank = resolve_result_redis({{"ANATOMIA_RESULT_CACHE_REDIS", " \t\n"}});
    LAPILLI_CHECK(blank && !*blank);
    const auto invalid =
        resolve_result_redis({{"ANATOMIA_RESULT_CACHE_REDIS", "redis://u:secret@host:65536"}});
    LAPILLI_CHECK(!invalid);
    LAPILLI_CHECK_EQ(invalid.error(), "Invalid ANATOMIA_RESULT_CACHE_REDIS");
    const auto scheme =
        resolve_result_redis({{"ANATOMIA_RESULT_CACHE_REDIS", "https://u:secret@host"}});
    LAPILLI_CHECK(!scheme);
    LAPILLI_CHECK_EQ(scheme.error(), "Invalid ANATOMIA_RESULT_CACHE_REDIS protocol");
    for (const auto* ttl : {"0", "-1", "1.5", "NaN", "9007199254740992", ""}) {
        const auto rejected = resolve_result_redis({{"ANATOMIA_RESULT_CACHE_REDIS", "redis://host"},
                                                    {"ANATOMIA_RESULT_CACHE_TTL_SECONDS", ttl}});
        LAPILLI_CHECK(!rejected);
        LAPILLI_CHECK_EQ(rejected.error(),
                         "ANATOMIA_RESULT_CACHE_TTL_SECONDS must be a positive integer");
    }
    const auto secure = resolve_result_redis({{"ANATOMIA_RESULT_CACHE_REDIS", " rediss://[::1] "},
                                              {"ANATOMIA_RESULT_CACHE_TTL_SECONDS", "0x78"}});
    LAPILLI_CHECK(secure && *secure); // No network activity at configuration time.
}

constexpr auto kAuthentication =
    "result Redis authenticates, selects a database and shares the same socket for EX and nil";
LAPILLI_TEST(kAuthentication) {
    const Session steps{
        {"*3\r\n$4\r\nAUTH\r\n$3\r\nu@r\r\n$3\r\np:w\r\n", "+OK\r\n"},
        {"*2\r\n$6\r\nSELECT\r\n$1\r\n2\r\n", "+OK\r\n"},
        {"*2\r\n$3\r\nGET\r\n$1\r\na\r\n", "$7\r\npayload\r\n"},
        {"*5\r\n$3\r\nSET\r\n$1\r\nb\r\n$4\r\njson\r\n$2\r\nEX\r\n$3\r\n120\r\n", "+OK\r\n"},
        {"*2\r\n$3\r\nGET\r\n$1\r\nc\r\n", "$-1\r\n"},
    };
    exercise({steps}, [](const auto& address) {
        const auto store = resolve_result_redis(
            {{"ANATOMIA_RESULT_CACHE_REDIS", "redis://u%40r:p%3Aw@" + address + "/2"},
             {"ANATOMIA_RESULT_CACHE_TTL_SECONDS", "1.2e2"}});
        LAPILLI_CHECK(store && *store);
        const auto value = (*store)->get("a");
        LAPILLI_CHECK(value && *value && **value == "payload");
        LAPILLI_CHECK((*store)->set("b", "json"));
        const auto missing = (*store)->get("c");
        LAPILLI_CHECK(missing && !*missing);
    });
}

constexpr auto kExpiration = "result Redis uses byte lengths, default EX and incremental reads";
LAPILLI_TEST(kExpiration) {
    const std::string bytes{"あ\0\r\n", 6};
    const std::string payload(1'048'577, 'p');
    const Session steps{
        {"*5\r\n$3\r\nSET\r\n$3\r\n鍵\r\n$6\r\n" + bytes + "\r\n$2\r\nEX\r\n$4\r\n3600\r\n",
         "+OK\r\n"},
        {"*2\r\n$3\r\nGET\r\n$3\r\n鍵\r\n", "$6\r\n" + bytes + "\r\n"},
        {"*2\r\n$3\r\nGET\r\n$1\r\np\r\n", "$1048577\r\n" + payload + "\r\n"},
        {"*2\r\n$3\r\nGET\r\n$1\r\ne\r\n", "$0\r\n\r\n"},
    };
    exercise({steps}, [&](const auto& address) {
        const auto store =
            resolve_result_redis({{"ANATOMIA_RESULT_CACHE_REDIS", "redis://" + address}}, 3000);
        LAPILLI_CHECK(store && *store);
        LAPILLI_CHECK((*store)->set("鍵", bytes));
        const auto raw = (*store)->get("鍵");
        LAPILLI_CHECK(raw && *raw && **raw == bytes);
        const auto value = (*store)->get("p");
        LAPILLI_CHECK(value && *value && **value == payload);
        const auto empty = (*store)->get("e");
        LAPILLI_CHECK(empty && *empty && (**empty).empty());
    });
}

constexpr auto kConcurrentLookups =
    "concurrent result lookups on one connection receive complete distinct replies";
LAPILLI_TEST(kConcurrentLookups) {
    const std::string get = "*2\r\n$3\r\nGET\r\n$1\r\na\r\n";
    const Session steps{{get, "$1\r\n1\r\n"}, {get, "$1\r\n2\r\n"}};
    exercise({steps}, [](const auto& address) {
        const auto store =
            resolve_result_redis({{"ANATOMIA_RESULT_CACHE_REDIS", "redis://" + address}});
        LAPILLI_CHECK(store && *store);
        std::optional<RedisRead> first;
        std::jthread other([&]() noexcept {
            // The test reads the first result only after joining this worker.
            first.emplace((*store)->get("a"));
        });
        const auto second = (*store)->get("a");
        other.join();
        LAPILLI_CHECK(first && *first && **first);
        LAPILLI_CHECK(second && *second);
        const auto pair = ***first + **second;
        LAPILLI_CHECK(pair == "12" || pair == "21");
    });
}

constexpr auto kCommandTimeout =
    "result Redis expires a stuck command, closes it and reconnects on the next request";
LAPILLI_TEST(kCommandTimeout) {
    const std::string get = "*2\r\n$3\r\nGET\r\n$1\r\na\r\n";
    exercise({{{get, std::nullopt}}, {{get, "$7\r\npayload\r\n"}}}, [](const auto& address) {
        const auto store =
            resolve_result_redis({{"ANATOMIA_RESULT_CACHE_REDIS", "redis://" + address}}, 300);
        LAPILLI_CHECK(store && *store);
        const auto failed = (*store)->get("a");
        LAPILLI_CHECK(!failed);
        LAPILLI_CHECK_EQ(failed.error(), "Redis result cache unavailable");
        const auto next = (*store)->get("a");
        LAPILLI_CHECK(next && *next && **next == "payload");
    });
}

constexpr auto kAuthTimeout = "result Redis expires AUTH before any late command can run";
LAPILLI_TEST(kAuthTimeout) {
    const Session steps{{"*2\r\n$4\r\nAUTH\r\n$3\r\npwd\r\n", std::nullopt}};
    exercise({steps}, [](const auto& address) {
        const auto store =
            resolve_result_redis({{"ANATOMIA_RESULT_CACHE_REDIS", "redis://:pwd@" + address}}, 300);
        LAPILLI_CHECK(store && *store);
        const auto failed = (*store)->get("late");
        LAPILLI_CHECK(!failed);
        LAPILLI_CHECK_EQ(failed.error(), "Redis result cache unavailable");
    });
}

constexpr auto kInvalidResp =
    "result Redis rejects malformed or oversized replies and masks server errors";
LAPILLI_TEST(kInvalidResp) {
    const std::string get = "*2\r\n$3\r\nGET\r\n$1\r\na\r\n";
    const std::vector<std::string> invalid = {"-ERR secret\r\n",
                                              "+OK\r\n",
                                              "$-2\r\n",
                                              "$1x\r\n",
                                              "$1\r\nx??",
                                              "$536870913\r\n",
                                              "$999999999999999999999999\r\n",
                                              "$4\r\nxy"};
    std::vector<Session> sessions;
    for (const auto& reply : invalid) sessions.push_back({{get, reply}});
    exercise(sessions, [&](const auto& address) {
        const auto store =
            resolve_result_redis({{"ANATOMIA_RESULT_CACHE_REDIS", "redis://" + address}});
        LAPILLI_CHECK(store && *store);
        for (std::size_t i = 0; i < invalid.size(); ++i) {
            const auto failed = (*store)->get("a");
            LAPILLI_CHECK(!failed);
            LAPILLI_CHECK_EQ(failed.error(), "Redis result cache unavailable");
        }
    });
}

constexpr auto kResponseDecoding =
    "RESP JSON validates bytes before decoding and retains escaped UTF-16 units";
LAPILLI_TEST(kResponseDecoding) {
    const std::string get = "*2\r\n$3\r\nGET\r\n$10\r\nanatomia:k\r\n";
    const Session steps{{get, "$3\r\n\"\xff\"\r\n"}, {get, "$8\r\n\"\\ud800\"\r\n"}};
    exercise({steps}, [](const auto& address) {
        const auto store = resolve_cache_store({{"ANATOMIA_CACHE_REDIS", "redis://" + address}});
        LAPILLI_CHECK(!store->get_value("k"));
        const auto hit = store->get_value("k");
        LAPILLI_CHECK(hit && hit->stringify() == R"("\ud800")");
    });
}

constexpr auto kCardPrefix =
    "optional card Redis uses prefixed keys and keeps command failures silent";
LAPILLI_TEST(kCardPrefix) {
    const Session steps{
        {"*3\r\n$3\r\nSET\r\n$10\r\nanatomia:k\r\n$2\r\n42\r\n", "-ERR unavailable\r\n"},
        {"*2\r\n$3\r\nGET\r\n$10\r\nanatomia:k\r\n", "$2\r\n42\r\n"},
    };
    exercise({steps}, [](const auto& address) {
        const auto store = resolve_cache_store({{"ANATOMIA_CACHE_REDIS", "redis://" + address}});
        LAPILLI_CHECK(store->set("k", 42));
        const auto hit = store->get("k");
        LAPILLI_CHECK(hit && *hit == 42);
    });
}

} // namespace
} // namespace anatomia::cache
