// Domain: delivery-surface
// @spec つなぎ方
#include "service/settings.hpp"

#include <lapilli/process.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <utility>

namespace anatomia::service {
namespace {
constexpr std::string_view kKey = "ANATOMIA_SERVICE_LINK_KEY";
constexpr std::string_view kClientId = "ANATOMIA_SERVICE_LINK_CLIENT_ID";
constexpr std::string_view kClientSecret = "ANATOMIA_SERVICE_LINK_CLIENT_SECRET";
constexpr std::string_view kCernereKeys = "ANATOMIA_SERVICE_LINK_CERNERE_KEYS";
constexpr std::string_view kCernereUrl = "ANATOMIA_SERVICE_LINK_CERNERE_URL";
constexpr std::string_view kListen = "ANATOMIA_SERVICE_LINK_LISTEN";
constexpr std::array kRequired{kKey, kClientId, kClientSecret, kCernereKeys};
constexpr std::array kOptional{kCernereUrl, kListen};
constexpr std::size_t kFingerprintLength = 64;

Unexpected<std::string> wrong(std::string_view name, std::string_view expected) {
    return Unexpected(std::string(name) + " must be " + std::string(expected));
}

std::string value_of(const ReadVariable& read, std::string_view name) {
    return std::string(lapilli::text::js_trim(read(name).value_or("")));
}

// A PEM kept on one line writes its line ends as a backslash and an n.
std::string unfold(std::string_view pem) {
    std::string out;
    out.reserve(pem.size());
    while (!pem.empty()) {
        const auto fold = pem.find("\\n");
        out.append(pem.substr(0, fold));
        if (fold == std::string_view::npos) break;
        out.push_back('\n');
        pem.remove_prefix(fold + 2);
    }
    if (!out.empty() && out.back() != '\n') out.push_back('\n');
    return out;
}

bool is_fingerprint(std::string_view text) {
    return text.size() == kFingerprintLength && std::ranges::all_of(text, [](char ch) {
               return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
           });
}

std::vector<std::string> split_fingerprints(std::string_view text) {
    std::vector<std::string> out;
    for (;;) {
        const auto comma = text.find(',');
        out.emplace_back(lapilli::text::js_trim(text.substr(0, comma)));
        if (comma == std::string_view::npos) return out;
        text.remove_prefix(comma + 1);
    }
}

std::optional<LinkSettings::Listen> parse_listen(std::string_view text) {
    const auto colon = text.rfind(':');
    if (colon == std::string_view::npos) return std::nullopt;
    auto address = text.substr(0, colon);
    if (address.starts_with('[') && address.ends_with(']'))
        address = address.substr(1, address.size() - 2);
    const auto digits = text.substr(colon + 1);
    LinkSettings::Listen out{.address = std::string(address), .port = 0};
    const auto* const end = digits.data() + digits.size();
    const auto parsed = std::from_chars(digits.data(), end, out.port);
    if (out.address.empty() || parsed.ec != std::errc{} || parsed.ptr != end || out.port == 0)
        return std::nullopt;
    return out;
}

void forget_variable(std::string_view name) {
    const std::string key(name);
#ifdef _WIN32
    (void)_putenv_s(key.c_str(), "");
#else
    (void)::unsetenv(key.c_str());
#endif
}
} // namespace

Expected<std::optional<LinkSettings>, std::string> read_link_settings(const ReadVariable& read) {
    const auto is_set = [&read](std::string_view name) { return !value_of(read, name).empty(); };
    if (std::ranges::none_of(kRequired, is_set) && std::ranges::none_of(kOptional, is_set))
        return std::optional<LinkSettings>{};
    const auto missing = std::ranges::find_if_not(kRequired, is_set);
    if (missing != kRequired.end()) {
        return Unexpected(std::string(*missing) +
                          " is required to open the entrance for other services");
    }

    LinkSettings out;
    out.private_key_pem = unfold(value_of(read, kKey));
    if (!out.private_key_pem.starts_with("-----BEGIN PRIVATE KEY-----"))
        return wrong(kKey, "an Ed25519 private key in PEM");
    out.client_id = value_of(read, kClientId);
    if (out.client_id.find(':') != std::string::npos) return wrong(kClientId, "without a colon");
    out.client_secret = value_of(read, kClientSecret);
    out.cernere_keys = split_fingerprints(value_of(read, kCernereKeys));
    if (out.cernere_keys.size() > 2 || !std::ranges::all_of(out.cernere_keys, is_fingerprint))
        return wrong(kCernereKeys, "one or two SHA-256 fingerprints in lowercase hex");
    out.cernere_url = value_of(read, kCernereUrl);
    if (!out.cernere_url.empty() && !out.cernere_url.starts_with("wss://"))
        return wrong(kCernereUrl, "a wss:// address");
    if (const auto listen = value_of(read, kListen); !listen.empty()) {
        out.listen = parse_listen(listen);
        if (!out.listen) return wrong(kListen, "<IP>:<port>");
    }
    return std::optional(std::move(out));
}

Expected<std::optional<LinkSettings>, std::string> take_link_settings() {
    const auto environment = lapilli::process::current_environment();
    auto out = read_link_settings([&environment](std::string_view name) {
        return lapilli::process::env_get(environment, name);
    });
    forget_variable(kKey);
    forget_variable(kClientSecret);
    return out;
}

} // namespace anatomia::service
