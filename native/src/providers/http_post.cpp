// @spec 実 LLM / embedder（任意）
#include "providers/http_post.hpp"

#include "common/js/json_diagnostic.hpp"

#include <lapilli/text.hpp>

#include <chrono>
#include <utility>

namespace anatomia::providers {
lapilli::http::ClientRequest json_post(std::string url, std::string body) {
    lapilli::http::ClientRequest request;
    request.method = "POST";
    request.url = std::move(url);
    request.headers = {{"accept", "application/json"}, {"content-type", "application/json"}};
    request.body = std::move(body);
    request.redirect = lapilli::http::RedirectMode::follow;
    request.max_redirects = 20;
    request.connect_timeout = std::chrono::seconds{10};
    request.timeout = std::chrono::minutes{10};
    request.max_body = kMaxText;
    request.user_agent = "anatomia";
    return request;
}

Expected<lapilli::Json, std::string> parse_json(std::string_view text) {
    try {
        return lapilli::json::parse(text,
                                    {.max_bytes = kMaxText, .max_elements = lapilli::unlimited});
    } catch (const lapilli::json::JsonError& error) {
        return Unexpected{js::json_syntax_error(text, error.what())};
    }
}

Expected<lapilli::Json, std::string> parse_response(std::string_view body) {
    const auto decoded = lapilli::text::sanitize_utf8(body);
    // Decoding removes one byte order mark.
    std::string_view text = decoded;
    if (text.starts_with("\ufeff")) text.remove_prefix(3);
    return parse_json(text);
}
} // namespace anatomia::providers
