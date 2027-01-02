#include "source_view_request.hpp"

#include "auth.hpp"

#include <lapilli/json.hpp>
#include <lapilli/text.hpp>
#include <lapilli/url.hpp>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace anatomia::web {
namespace {
constexpr std::array kForwardingHeaders{"forwarded", "x-forwarded-for", "x-forwarded-host",
                                        "x-real-ip", "cf-connecting-ip"};

bool valid_authority(std::string_view host) {
    if (host.empty()) return false;
    const bool bracketed = host.front() == '[';
    const auto end = host.find(bracketed ? ']' : ':');
    if (bracketed && (end == std::string_view::npos || end == 1)) return false;
    const auto name = host.substr(0, end);
    if (bracketed) {
        if (name.substr(1).find_first_not_of("0123456789abcdefABCDEF:.") != std::string_view::npos)
            return false;
    } else if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz"
                                                      "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") !=
                                   std::string_view::npos) {
        return false;
    }
    if (end == std::string_view::npos) return true;
    const auto port = host.substr(bracketed ? end + 1 : end);
    return port.empty() ||
           (port.starts_with(':') && port.size() > 1 &&
            port.substr(1).find_first_not_of("0123456789") == std::string_view::npos);
}

bool local_authority(std::string_view host) {
    if (!valid_authority(host)) return false;
    const auto url = lapilli::url::parse("http://" + std::string(host));
    if (!url) return false;
    const auto name = url->bare_hostname();
    return name == "localhost" || name == "::1" ||
           (name.starts_with("127.") && lapilli::url::parse_ipv4(name).has_value());
}
bool has_forwarding_header(const lapilli::http::ServerRequest& request) {
    for (const auto& [key, value] : request.headers) {
        const auto name = lapilli::text::ascii_lower(key);
        if (std::ranges::find(kForwardingHeaders, name) != kForwardingHeaders.end() &&
            !lapilli::text::js_trim(value).empty())
            return true;
    }
    return false;
}

bool valid_origin(const lapilli::http::ServerRequest& request) {
    std::optional<std::string_view> host;
    std::optional<std::string_view> origin;
    for (const auto& [key, value] : request.headers) {
        const auto name = lapilli::text::ascii_lower(key);
        if (name != "host" && name != "origin") continue;
        auto& field = name == "host" ? host : origin;
        if (field) return false;
        field = value;
    }
    if (!host || !local_authority(*host)) return false;
    if (!origin || origin->empty()) return true;
    const auto url = lapilli::url::parse(*origin);
    return url && url->host() == *host;
}
} // namespace

LaunchOrigin classify_launch_request(const lapilli::http::ServerRequest& request) {
    if (!is_loopback_host(request.remote_address)) return LaunchOrigin::RemoteClient;
    if (has_forwarding_header(request)) return LaunchOrigin::Forwarded;
    if (!valid_origin(request)) return LaunchOrigin::CrossOrigin;
    return LaunchOrigin::Local;
}

std::string_view remote_launch_message(LaunchOrigin origin) noexcept {
    switch (origin) {
        case LaunchOrigin::Local: return {};
        case LaunchOrigin::CrossOrigin:
            return "別のサイトからの起動要求は受け付けません。Anatomia "
                   "の画面から操作してください。";
        case LaunchOrigin::RemoteClient:
        case LaunchOrigin::Forwarded: break;
    }
    return "Tela はこのサーバーの PC "
           "上に開きます。別の端末や中継経由の画面からは起動できません。"
           "サーバーの PC で Anatomia "
           "を開いて操作するか、表示されたファイルと行を参照してください。";
}

std::optional<lapilli::http::ServerResponse> launch_refusal(
    const lapilli::http::ServerRequest& request, const LaunchClassifier& classify) {
    using Response = lapilli::http::ServerResponse;
    const auto body = lapilli::json::try_parse(request.body);
    if (!body) {
        return Response::text(
            400,
            R"({"ok":false,"reason":"invalid-request","message":"JSON の本文で file と line を指定してください。"})",
            "application/json");
    }
    // source-view.ts reads body.file before classifying the caller. JSON null raises
    // a TypeError there and Hono translates it to its default 500 response.
    if (body->is_null())
        return Response::text(500, "Internal Server Error", "text/plain; charset=UTF-8");
    const auto where = classify(request);
    if (where == LaunchOrigin::Local) return std::nullopt;
    const char* reason = "remote-client";
    if (where == LaunchOrigin::CrossOrigin) reason = "cross-origin";
    if (where == LaunchOrigin::Forwarded) reason = "forwarded";
    lapilli::Json result = {
        {"ok", false}, {"reason", reason}, {"message", remote_launch_message(where)}};
    if (body->contains("file") && body->at("file").is_string()) result["file"] = body->at("file");
    if (body->contains("line") && body->at("line").is_number()) result["line"] = body->at("line");
    return Response::text(403, lapilli::json::stringify(result), "application/json");
}

} // namespace anatomia::web
