#include "web/discord_attachment.hpp"

#include "common/external_wait.hpp"
#include "domains/authoring/document.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>
#include <lapilli/url.hpp>

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::web {
namespace {
namespace http = lapilli::http;
using lapilli::Json;
template <class T>
using Result = Expected<T, DiscordAttachmentFailure>;

constexpr std::array<std::string_view, 6> kDiscordHosts{"discord.com",        "www.discord.com",
                                                        "canary.discord.com", "ptb.discord.com",
                                                        "discordapp.com",     "www.discordapp.com"};
constexpr std::array<std::string_view, 2> kCdnHosts{"cdn.discordapp.com", "media.discordapp.net"};
constexpr std::array kRedirects{301, 302, 303, 307, 308};
// What Node's fetch sends. Discord may refuse an agent it does not know.
constexpr std::string_view kUserAgent = "node";

Unexpected<DiscordAttachmentFailure> refuse(std::string message, int status) {
    return Unexpected(DiscordAttachmentFailure{status, std::move(message)});
}

Unexpected<DiscordAttachmentFailure> too_large(std::size_t limit) {
    return refuse("attachment exceeds " + std::to_string(limit) + " bytes", 413);
}

struct MessageReference {
    std::string channel;
    std::string message;
};

bool snowflake(std::string_view text) {
    return text.size() >= 15 && text.size() <= 22 &&
           text.find_first_not_of("0123456789") == std::string_view::npos;
}

Result<MessageReference> parse_reference(std::string_view text) {
    const auto url = lapilli::url::parse(text);
    if (!url)
        return refuse("discordMessageUrl must be an absolute Discord message/thread URL", 400);
    if (url->protocol != "https:" ||
        std::ranges::find(kDiscordHosts, url->hostname) == kDiscordHosts.end())
        return refuse("discordMessageUrl host is not Discord", 400);
    auto parts = lapilli::text::split(url->pathname, '/');
    std::erase_if(parts, [](const std::string& part) { return part.empty(); });
    if (parts.empty() || parts.front() != "channels" || (parts.size() != 3 && parts.size() != 4))
        return refuse("Discord URL must identify one message or forum thread", 400);
    if (!snowflake(parts.at(2)) || !snowflake(parts.back()))
        return refuse("Discord URL contains an invalid snowflake", 400);
    return MessageReference{parts.at(2), parts.back()};
}

Result<std::string> trusted_cdn_url(const std::optional<lapilli::url::Url>& url) {
    if (!url) return refuse("Discord returned an invalid attachment URL", 502);
    if (url->protocol != "https:" || std::ranges::find(kCdnHosts, url->hostname) == kCdnHosts.end())
        return refuse("Discord attachment URL is outside the trusted CDN", 502);
    return url->href();
}

// The payload is external. Records without these members are not attachments.
bool is_attachment(const Json& value) {
    return value.is_object() &&
           std::ranges::all_of(std::array{"id", "filename", "url"}, [&](const char* key) {
               return value.contains(key) && value.at(key).is_string();
           });
}

bool is_markdown(const Json& attachment) {
    const auto name = lapilli::text::ascii_lower(attachment.at("filename").get<std::string>());
    if (name.ends_with(".md") || name.ends_with(".markdown") || name.ends_with(".txt")) return true;
    if (!attachment.contains("content_type") || attachment.at("content_type").is_null())
        return false;
    const auto type =
        lapilli::text::ascii_lower(domains::authoring::text_value(attachment.at("content_type")));
    return std::ranges::any_of(std::array<std::string_view, 2>{"text/markdown", "text/plain"},
                               [&](std::string_view wanted) {
                                   return type == wanted ||
                                          type.starts_with(std::string(wanted) + ";");
                               });
}

Result<Json> select_attachment(const Json& message, const DiscordAttachmentRequest& request) {
    std::vector<Json> candidates;
    for (const auto& item : message.at("attachments")) {
        if (!is_attachment(item) || !is_markdown(item)) continue;
        if (request.attachment_id && item.at("id") != *request.attachment_id) continue;
        if (request.attachment_name && item.at("filename") != *request.attachment_name) continue;
        candidates.push_back(item);
    }
    if (candidates.empty())
        return refuse("no matching Markdown/text attachment on the Discord message", 404);
    if (candidates.size() == 1) return candidates.front();
    std::vector<std::string> names;
    for (const auto& item : candidates) names.push_back(item.at("filename").get<std::string>());
    return refuse("multiple compatible attachments; choose attachmentId or attachmentName: " +
                      lapilli::text::js_join(names, ", "),
                  409);
}

// A transport failure has no status of its own, so the route answers it like any other error.
Result<http::ClientResponse> send(const DiscordFetch& fetch, const http::ClientRequest& request,
                                  std::optional<std::size_t> limit = std::nullopt) {
    try {
        const ExternalWait wait;
        return fetch(request);
    } catch (const http::FetchError& error) {
        if (limit && error.kind() == http::FetchErrorKind::too_large) return too_large(*limit);
        return refuse("fetch failed", 500);
    }
}

Result<Json> lookup(const DiscordFetch& fetch, const std::string& token,
                    const MessageReference& reference) {
    http::ClientRequest request;
    request.url = "https://discord.com/api/v10/channels/" + reference.channel + "/messages/" +
                  reference.message;
    request.headers = {{"Authorization", "Bot " + token}, {"Accept", "application/json"}};
    request.redirect = http::RedirectMode::error;
    request.user_agent = kUserAgent;
    const auto response = send(fetch, request);
    if (!response) return Unexpected(response.error());
    if (!response->ok()) {
        return refuse("Discord message lookup failed (" + std::to_string(response->status) + ")",
                      response->status == 404 ? 404 : 502);
    }
    auto message = lapilli::json::try_parse(response->body);
    if (!message) return refuse("Discord message response is not JSON", 502);
    if (!message->is_object() || !message->contains("attachments") ||
        !message->at("attachments").is_array())
        return refuse("Discord message response is malformed", 502);
    return std::move(*message);
}

// new URL(location, current). A malformed absolute address must not turn into a relative path.
std::optional<lapilli::url::Url> resolve_location(std::string_view location,
                                                  std::string_view current) {
    const auto scheme = location.substr(0, location.find_first_of(":/?#"));
    if (scheme.size() < location.size() && location.at(scheme.size()) == ':')
        return lapilli::url::parse(location);
    const auto base = lapilli::url::parse(current);
    return base ? base->resolve(location) : std::nullopt;
}

// Every hop is visible here, so each one is checked before it is requested.
Result<std::string> download_text(const DiscordFetch& fetch, std::string_view initial,
                                  std::size_t max_bytes) {
    auto current = trusted_cdn_url(lapilli::url::parse(initial));
    for (int hop = 0; hop <= 3; ++hop) {
        if (!current) return Unexpected(current.error());
        http::ClientRequest request;
        request.url = *current;
        request.headers = {{"Accept", "text/markdown,text/plain;q=0.9"}};
        request.redirect = http::RedirectMode::manual;
        request.user_agent = kUserAgent;
        request.max_body = max_bytes;
        auto response = send(fetch, request, max_bytes);
        if (!response) return Unexpected(response.error());
        if (std::ranges::find(kRedirects, response->status) == kRedirects.end()) {
            if (response->ok()) return std::move(response->body);
            return refuse(
                "Discord attachment download failed (" + std::to_string(response->status) + ")",
                502);
        }
        const auto location = response->header("location").value_or("");
        if (location.empty()) return refuse("Discord CDN redirect has no location", 502);
        const auto next = resolve_location(location, *current);
        if (!next) return refuse("Invalid URL", 500);
        current = trusted_cdn_url(next);
    }
    if (!current) return Unexpected(current.error());
    return refuse("Discord CDN redirect limit exceeded", 502);
}
} // namespace

DiscordAttachmentLoader::DiscordAttachmentLoader(std::string bot_token, DiscordFetch fetch,
                                                 std::size_t max_bytes)
    : token_(std::move(bot_token)), fetch_(std::move(fetch)), max_bytes_(max_bytes) {}

Result<DownloadedDiscordAttachment> DiscordAttachmentLoader::download(
    const DiscordAttachmentRequest& request) const {
    const auto reference = parse_reference(request.message_url);
    if (!reference) return Unexpected(reference.error());
    const auto message = lookup(fetch_, token_, *reference);
    if (!message) return Unexpected(message.error());
    const auto attachment = select_attachment(*message, request);
    if (!attachment) return Unexpected(attachment.error());
    const auto size = attachment->contains("size") && attachment->at("size").is_number()
                          ? lapilli::json::js_number_value(attachment->at("size"))
                          : -1;
    if (!lapilli::js_math::js_is_safe_integer(size) || size < 0)
        return refuse("Discord attachment size is invalid", 502);
    if (size > static_cast<double>(max_bytes_)) return too_large(max_bytes_);
    auto bytes = download_text(fetch_, attachment->at("url").get<std::string>(), max_bytes_);
    if (!bytes) return Unexpected(bytes.error());
    if (!lapilli::text::is_valid_utf8(*bytes))
        return refuse("Discord attachment is not valid UTF-8 text", 415);

    DownloadedDiscordAttachment result;
    result.id = attachment->at("id").get<std::string>();
    result.name = attachment->at("filename").get<std::string>();
    result.size = bytes->size();
    result.content_type = attachment->value("content_type", Json(nullptr));
    // No segment of the label may carry a separator out of the Discord payload.
    result.source_label = "discord://" + reference->channel + "/" + reference->message + "/" +
                          lapilli::url::encode_uri_component(result.id) + "/" +
                          lapilli::url::encode_uri_component(result.name);
    // TextDecoder drops one byte order mark.
    result.text = bytes->starts_with("\xEF\xBB\xBF") ? bytes->substr(3) : std::move(*bytes);
    return result;
}

} // namespace anatomia::web
