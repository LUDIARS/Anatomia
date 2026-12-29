#include "auth.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>
#include <lapilli/url.hpp>

namespace anatomia::web {
namespace {
std::string normalized_host(std::string_view name) {
    auto host = lapilli::text::ascii_lower(lapilli::text::js_trim(name));
    if (host.starts_with('[')) host.erase(0, 1);
    if (host.ends_with(']')) host.pop_back();
    return host;
}

bool is_mutation(std::string_view method) {
    const auto upper = lapilli::text::ascii_upper(method);
    return upper == "POST" || upper == "PUT" || upper == "PATCH" || upper == "DELETE";
}
} // namespace

std::string resolve_web_token(std::string_view raw) { return lapilli::text::js_trim(raw); }

bool is_loopback_host(std::string_view hostname) {
    const auto host = normalized_host(hostname);
    return host == "localhost" || host == "::1" || host.starts_with("127.") ||
           host.starts_with("::ffff:127.");
}

Expected<std::string, std::string> bind_address(std::string_view hostname, std::string_view token) {
    if (resolve_web_token(token).empty() && !is_loopback_host(hostname)) {
        return Unexpected("anatomia web: refusing to bind non-loopback address \"" +
                          std::string(hostname) +
                          "\" without ANATOMIA_WEB_TOKEN. "
                          "Mutation routes (POST/DELETE, incl. LLM-billed analyze jobs) would be "
                          "reachable unauthenticated. Set ANATOMIA_WEB_TOKEN=<secret> "
                          "(clients then send \"Authorization: Bearer <secret>\") "
                          "or bind a loopback address (default 127.0.0.1).");
    }
    // Lapilli listens on numeric addresses only. Never resolve a loopback-looking DNS name.
    auto host = normalized_host(hostname);
    if (host == "localhost") return std::string("127.0.0.1");
    if (host.starts_with("127.")) {
        if (auto canonical = lapilli::url::parse_ipv4_host(host)) return *canonical;
    }
    return host;
}

bool mutation_authorized(const lapilli::http::ServerRequest& request, std::string_view token) {
    if (token.empty() || !is_mutation(request.method)) return true;
    std::optional<std::string_view> authorization;
    for (const auto& [key, value] : request.headers) {
        if (!lapilli::text::ascii_iequals(key, "authorization")) continue;
        if (authorization) return false;
        authorization = value;
    }
    if (!authorization) return false;
    const auto header = lapilli::text::js_trim(*authorization);
    const std::string_view scheme = "Bearer";
    const std::string_view value = header;
    if (!lapilli::text::ascii_iequals(value.substr(0, scheme.size()), scheme)) return false;
    const auto suffix = value.substr(scheme.size());
    const auto credential = lapilli::text::js_trim_start(suffix);
    if (credential.empty() || credential.size() == suffix.size()) return false;
    return lapilli::crypto::constant_time_equal(lapilli::crypto::sha256_raw(credential),
                                                lapilli::crypto::sha256_raw(token));
}

} // namespace anatomia::web
