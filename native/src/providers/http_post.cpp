// @spec 実 LLM / embedder（任意）
#include "providers/http_post.hpp"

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

lapilli::Json parse_response(const std::string& body) {
    return lapilli::json::parse(body, {.max_bytes = kMaxText, .max_elements = lapilli::unlimited});
}
} // namespace anatomia::providers
