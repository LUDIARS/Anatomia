#include "redis_client.hpp"

#include <lapilli/budget.hpp>
#include <lapilli/http/tls.hpp>
#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>
#include <lapilli/url.hpp>

#include <boost/asio.hpp>
#include <boost/asio/ssl.hpp>

#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace anatomia::cache {
namespace {

namespace asio = boost::asio;
namespace ssl = asio::ssl;
using Tcp = asio::ip::tcp;
using Clock = std::chrono::steady_clock;
using Deadline = Clock::time_point;
using Args = std::initializer_list<std::string_view>;
using Error = boost::system::error_code;

constexpr std::string_view kBadUrl = "Invalid ANATOMIA_RESULT_CACHE_REDIS";
constexpr std::string_view kCrlf = "\r\n";
// RESP2 inline header bound (PROTO_INLINE_MAX_SIZE) and per-read buffer.
constexpr std::size_t kHeaderLimit = 64U << 10;
constexpr std::size_t kChunkSize = 8192;

struct Endpoint {
    std::string host = "localhost";
    std::string port = "6379";
    std::string username;
    std::string password;
    std::string database;
    bool tls = false;
    bool valid = true;
};

[[nodiscard]] bool parse_port(std::string_view port, Endpoint& target) {
    if (port.empty()) return true;
    unsigned short number{};
    const auto end = port.data() + port.size();
    const auto parsed = std::from_chars(port.data(), end, number);
    if (parsed.ec != std::errc{} || parsed.ptr != end) return false;
    target.port = std::to_string(number);
    return true;
}

// Non-special URLs have opaque hosts. In particular a percent-encoded hostname must
// not be decoded as an HTTP URL and redirect the credentials to another host.
[[nodiscard]] bool parse_host_port(std::string_view host_port, Endpoint& target) {
    if (host_port.starts_with('[')) {
        const auto close = host_port.find(']');
        if (close == std::string_view::npos) return false;
        const auto literal = host_port.substr(1, close - 1);
        Error error;
        const auto address = asio::ip::make_address_v6(literal, error);
        if (literal.contains('%') || error) return false;
        target.host = address.to_string();
        if (close + 1 == host_port.size()) return true;
        if (host_port[close + 1] != ':') return false;
        return parse_port(host_port.substr(close + 2), target);
    }
    const auto colon = host_port.find(':');
    const auto host = host_port.substr(0, colon);
    if (host.empty() || host.contains('\0') ||
        host.find_first_of(" <>[\\]^|") != std::string_view::npos) {
        return false;
    }
    target.host = host;
    return colon == std::string_view::npos || parse_port(host_port.substr(colon + 1), target);
}

// Match node-redis's decodeURIComponent during lazy initialization. A bad escape
// makes the client unavailable on first use, while URL validation itself can succeed.
void credentials(std::string_view userinfo, Endpoint& target) {
    const auto colon = userinfo.find(':');
    const auto user = lapilli::url::decode_uri_component(userinfo.substr(0, colon));
    const auto password = lapilli::url::decode_uri_component(
        colon == std::string_view::npos ? std::string_view{} : userinfo.substr(colon + 1));
    if (!user || !password) {
        target.valid = false;
        return;
    }
    target.username = *user;
    target.password = *password;
}

[[nodiscard]] bool parse_authority(std::string_view authority, Endpoint& target) {
    if (authority.empty()) return true;
    const auto at = authority.rfind('@');
    if (at == std::string_view::npos) return parse_host_port(authority, target);
    credentials(authority.substr(0, at), target);
    return parse_host_port(authority.substr(at + 1), target);
}

// Lapilli keeps non-special URLs opaque. Interpret only the Redis authority and database.
[[nodiscard]] Expected<Endpoint, std::string> parse_endpoint(std::string_view url) {
    const auto parsed = lapilli::url::parse(url);
    if (!parsed) return Unexpected(std::string(kBadUrl));
    if (parsed->protocol != "redis:" && parsed->protocol != "rediss:") {
        return Unexpected(std::string(kBadUrl) + " protocol");
    }

    Endpoint result;
    result.tls = parsed->protocol == "rediss:";
    std::string_view path = parsed->opaque;
    if (path.starts_with("//")) {
        path.remove_prefix(2);
        const auto authority = path.substr(0, path.find_first_of("/?#"));
        path.remove_prefix(authority.size());
        if (!parse_authority(authority, result)) return Unexpected(std::string(kBadUrl));
    }
    path = path.substr(0, path.find_first_of("?#"));
    if (path.size() > 1) {
        const double db = lapilli::js_math::js_to_number(path.substr(1));
        if (std::isnan(db)) result.valid = false;
        if (db != 0) result.database = lapilli::json::number_to_js_string(db);
    }
    return result;
}

// Bulk lengths count bytes. CR, LF and embedded NUL have no framing meaning inside a value.
[[nodiscard]] std::optional<std::string> encode(Args args) {
    std::string out = "*" + std::to_string(args.size()) + "\r\n";
    for (const auto arg : args) {
        if (arg.size() > kRedisStringLimit) return std::nullopt;
        out += "$" + std::to_string(arg.size()) + "\r\n";
        out += arg;
        out += kCrlf;
    }
    return out;
}

// Thread-safety: thread-compatible, non-reentrant. Session access is serialized by the client.
// A timed-out query can finish in Asio but owns no socket, operation or caller references.
class Dns {
public:
    [[nodiscard]] Tcp::resolver::results_type lookup(const Endpoint& target, Deadline deadline) {
        Error ec;
        if (const auto address = asio::ip::make_address(target.host, ec); !ec) {
            unsigned short port{};
            const auto end = target.port.data() + target.port.size();
            const auto parsed = std::from_chars(target.port.data(), end, port);
            if (parsed.ec != std::errc{} || parsed.ptr != end) return {};
            return Tcp::resolver::results_type::create(Tcp::endpoint(address, port), target.host,
                                                       target.port);
        }
        Tcp::resolver resolver(io_);
        auto result = std::make_shared<Tcp::resolver::results_type>();
        io_.restart();
        resolver.async_resolve(target.host, target.port,
                               [result](Error error, Tcp::resolver::results_type resolved) {
                                   if (!error) *result = std::move(resolved);
                               });
        while (result->empty() && Clock::now() < deadline && io_.run_one_until(deadline) != 0) {
            // Drain any expired lookups before handling this query's result.
        }
        resolver.cancel();
        return std::move(*result);
    }

private:
    asio::io_context io_;
};

// Thread-safety: thread-compatible, non-reentrant. Only the owning client drives this event loop.
class Connection {
public:
    // Complete TLS and Redis initialization before sending any cache command.
    [[nodiscard]] bool open(const Endpoint& target, Dns& dns, Deadline deadline) {
        if (!target.valid) return false;
        auto endpoints = dns.lookup(target, deadline);
        if (endpoints.empty() ||
            !run(deadline, [&](auto done) { asio::async_connect(socket_, endpoints, done); }))
            return false;
        if (target.tls && !start_tls(target.host, deadline)) return false;
        if (!target.username.empty()) {
            if (!ok({"AUTH", target.username, target.password}, deadline)) return false;
        } else if (!target.password.empty() && !ok({"AUTH", target.password}, deadline)) {
            return false;
        }
        return target.database.empty() || ok({"SELECT", target.database}, deadline);
    }

    // A single command is outstanding. Reject replies of the wrong kind and trailing bytes.
    [[nodiscard]] bool exchange(Args args, std::optional<std::string>& value, Deadline deadline) {
        command_error_ = false;
        const auto request = encode(args);
        if (!request || !run(deadline, [&](auto done) {
                const auto bytes = asio::buffer(*request);
                if (tls_)
                    asio::async_write(*tls_, bytes, done);
                else
                    asio::async_write(socket_, bytes, done);
            }))
            return false;

        std::string reply;
        while (!reply.contains(kCrlf)) {
            if (!receive(reply, kHeaderLimit, deadline)) return false;
        }
        if (reply.starts_with('-')) {
            command_error_ = reply.find(kCrlf) + kCrlf.size() == reply.size();
            return false;
        }
        if (*args.begin() != "GET") return reply == "+OK\r\n";
        return read_bulk(reply, value, deadline);
    }

    [[nodiscard]] bool command_error() const noexcept { return command_error_; }

private:
    // GET accepts a null bulk or a bounded byte count and a final CRLF.
    [[nodiscard]] bool read_bulk(std::string& reply, std::optional<std::string>& value,
                                 Deadline deadline) {
        if (reply == "$-1\r\n") return true;
        if (!reply.starts_with('$')) return false;

        const auto header_end = reply.find(kCrlf);
        std::size_t size{};
        const auto last = reply.data() + header_end;
        const auto parsed = std::from_chars(reply.data() + 1, last, size);
        if (parsed.ec != std::errc{} || parsed.ptr != last || size > kRedisStringLimit)
            return false;
        reply.erase(0, header_end + kCrlf.size());
        const auto framed = lapilli::checked_add(size, kCrlf.size());
        while (reply.size() < framed) {
            if (!receive(reply, framed, deadline)) return false;
        }
        if (reply.size() != framed || !reply.ends_with(kCrlf)) return false;
        reply.resize(size);
        value = std::move(reply);
        return true;
    }

    // All stages spend the same deadline. Drain cancellation before releasing caller-owned buffers.
    template <class Start>
    [[nodiscard]] bool run(Deadline deadline, Start start) {
        if (Clock::now() >= deadline) return false;
        bool succeeded = false;
        io_.restart();
        const auto complete = [&succeeded](Error error, auto&&...) {
            // All asynchronous completions run here on the requesting thread.
            succeeded = !error;
        };
        start(complete);
        io_.run_until(deadline);
        if (succeeded && Clock::now() < deadline) return true;
        Error ignored;
        // End the send stream before closing with a read still outstanding.
        socket_.shutdown(Tcp::socket::shutdown_send, ignored);
        socket_.close(ignored);
        io_.restart();
        io_.run();
        return false;
    }

    [[nodiscard]] bool start_tls(const std::string& host, Deadline deadline) {
        context_.emplace(ssl::context::tls_client);
        lapilli::http::configure_client_tls(context_->native_handle());
        tls_.emplace(socket_, *context_);
        if (!lapilli::http::set_server_name(tls_->native_handle(), host)) return false;
        tls_->set_verify_mode(ssl::verify_peer);
        tls_->set_verify_callback(ssl::host_name_verification(host));
        return run(deadline,
                   [&](auto done) { tls_->async_handshake(ssl::stream_base::client, done); });
    }

    [[nodiscard]] bool ok(Args args, Deadline deadline) {
        std::optional<std::string> unused;
        return exchange(args, unused, deadline);
    }

    // Grow by bytes actually read, never by a length asserted in a RESP header.
    [[nodiscard]] bool receive(std::string& out, std::size_t limit, Deadline deadline) {
        if (out.size() >= limit) return false;
        std::array<char, kChunkSize> chunk{};
        const auto bytes = asio::buffer(chunk, limit - out.size());
        std::size_t read{};
        const bool success = run(deadline, [&](auto done) {
            const auto complete = [&read, done](Error error, std::size_t count) {
                read = count;
                done(error);
            };
            if (tls_)
                tls_->async_read_some(bytes, complete);
            else
                socket_.async_read_some(bytes, complete);
        });
        if (!success || read == 0 || read > bytes.size()) return false;
        out.append(chunk.data(), read);
        return true;
    }

    asio::io_context io_;
    Tcp::socket socket_{io_};
    std::optional<ssl::context> context_;
    std::optional<ssl::stream<Tcp::socket&>> tls_;
    bool command_error_ = false;
};

// Thread-safety: thread-safe, non-reentrant. The command lock includes waiting time in the
// deadline.
class [[clang::capability("mutex")]] CommandLock {
public:
    [[nodiscard, clang::try_acquire_capability(true)]] bool enter(Deadline until) {
        try {
            return mutex_.try_lock_until(until);
        } catch (const std::system_error&) {
            return false;
        }
    }
    [[clang::release_capability()]] void leave() noexcept { mutex_.unlock(); }

private:
    std::timed_mutex mutex_;
};

class RespClient final : public RedisLike {
public:
    RespClient(Endpoint endpoint, int timeout_ms, RedisReconnect reconnect)
        : endpoint_(std::move(endpoint)),
          timeout_(timeout_ms),
          reconnect_(reconnect),
          disabled_(false) {}

    [[nodiscard]] RedisRead get(std::string_view key) noexcept override {
        try {
            auto raw = get_bytes(key);
            if (raw && *raw && !lapilli::text::is_valid_utf8(**raw))
                **raw = lapilli::text::sanitize_utf8(**raw);
            return raw;
        } catch (...) {
            return unavailable();
        }
    }

    [[nodiscard]] RedisRead get_bytes(std::string_view key) noexcept override {
        return execute({"GET", key});
    }

    [[nodiscard]] RedisWrite set(std::string_view key, std::string_view value,
                                 std::optional<double> ttl_seconds) noexcept override {
        try {
            const auto result = ttl_seconds
                                    ? execute({"SET", key, value, "EX",
                                               lapilli::json::number_to_js_string(*ttl_seconds)})
                                    : execute({"SET", key, value});
            if (!result) return Unexpected(result.error());
            return true;
        } catch (...) {
            return unavailable();
        }
    }

private:
    [[nodiscard]] static Unexpected<std::string> unavailable() {
        return Unexpected(std::string("Redis unavailable"));
    }

    // Failed initial connections disable the optional card store. The separate result
    // store drops its socket and retries only if the caller requests another command.
    [[nodiscard]] bool connect(Deadline deadline) __attribute__((requires_capability(lock_))) {
        if (disabled_ || Clock::now() >= deadline) return false;
        if (connection_) return true;
        auto candidate = std::make_unique<Connection>();
        if (!candidate->open(endpoint_, dns_, deadline)) return false;
        connection_ = std::move(candidate);
        return true;
    }

    // The same deadline covers waiting for a previous command and all network activity.
    [[nodiscard]] RedisRead execute(Args args) noexcept {
        const auto deadline = Clock::now() + timeout_;
        if (!lock_.enter(deadline)) return unavailable();
        std::optional<std::string> value;
        bool success = false;
        try {
            success = connect(deadline) && connection_->exchange(args, value, deadline);
        } catch (...) {
            success = false;
        }
        if (!success) {
            if (reconnect_ == RedisReconnect::NextRequest) {
                connection_.reset();
            } else if (!connection_ || !connection_->command_error()) {
                connection_.reset();
                disabled_ = true;
            }
        }
        lock_.leave();
        if (!success) return unavailable();
        return value;
    }

    Endpoint endpoint_;
    std::chrono::milliseconds timeout_;
    RedisReconnect reconnect_;
    CommandLock lock_;
    Dns dns_ __attribute__((guarded_by(lock_)));
    std::unique_ptr<Connection> connection_ __attribute__((guarded_by(lock_)));
    bool disabled_ __attribute__((guarded_by(lock_)));
};

} // namespace

Expected<std::shared_ptr<RedisLike>, std::string> create_redis_client(
    std::string_view url, int timeout_ms, RedisReconnect reconnect) noexcept {
    try {
        auto target = parse_endpoint(url);
        if (!target) return Unexpected(target.error());
        return std::shared_ptr<RedisLike>(
            std::make_shared<RespClient>(std::move(*target), timeout_ms, reconnect));
    } catch (...) {
        return Unexpected(std::string(kBadUrl));
    }
}

} // namespace anatomia::cache
