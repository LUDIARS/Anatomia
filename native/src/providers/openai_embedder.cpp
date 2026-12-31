// @spec 実 LLM / embedder（任意）
#include "providers/openai_embedder.hpp"

#include "common/external_wait.hpp"
#include "common/types.hpp"
#include "providers/http_post.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>
#include <lapilli/url.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace anatomia::providers {
namespace {
using Vectors = std::vector<std::vector<double>>;

// The HTTP client drops the reason phrase, so name the statuses embedding servers answer with.
std::string_view reason(int status) {
    constexpr std::array kPhrases{
        std::pair{400, std::string_view{"Bad Request"}},
        std::pair{401, std::string_view{"Unauthorized"}},
        std::pair{402, std::string_view{"Payment Required"}},
        std::pair{403, std::string_view{"Forbidden"}},
        std::pair{404, std::string_view{"Not Found"}},
        std::pair{405, std::string_view{"Method Not Allowed"}},
        std::pair{408, std::string_view{"Request Timeout"}},
        std::pair{409, std::string_view{"Conflict"}},
        std::pair{413, std::string_view{"Payload Too Large"}},
        std::pair{415, std::string_view{"Unsupported Media Type"}},
        std::pair{422, std::string_view{"Unprocessable Entity"}},
        std::pair{429, std::string_view{"Too Many Requests"}},
        std::pair{500, std::string_view{"Internal Server Error"}},
        std::pair{501, std::string_view{"Not Implemented"}},
        std::pair{502, std::string_view{"Bad Gateway"}},
        std::pair{503, std::string_view{"Service Unavailable"}},
        std::pair{504, std::string_view{"Gateway Timeout"}},
    };
    const auto* const found =
        std::ranges::find(kPhrases, status, [](const auto& p) { return p.first; });
    return found == kPhrases.end() ? std::string_view{} : found->second;
}

Unexpected<ProviderFailure> failure(ProviderError code, std::string message) {
    return Unexpected{ProviderFailure{code, std::move(message)}};
}

ProviderResult<std::vector<double>> numbers(const Json& values) {
    if (!values.is_array())
        return failure(ProviderError::Response, "embeddings response has no embedding array");
    std::vector<double> vector;
    vector.reserve(values.size());
    for (const auto& value : values) {
        if (!value.is_number())
            return failure(ProviderError::Response, "embeddings response has a non-numeric value");
        vector.push_back(lapilli::json::js_number_value(value));
    }
    return vector;
}

// Honour the per-item index and fall back to the response order. A position the server leaves out
// stays empty, which has no similarity to anything.
ProviderResult<Vectors> collect(const Json& response, std::size_t count) {
    Vectors vectors(count);
    if (!response.is_object()) {
        if (!response.is_null()) return vectors;
        return failure(ProviderError::Response, "Cannot read properties of null (reading 'data')");
    }
    const auto data = response.find("data");
    if (data == response.end() || !data->is_array()) return vectors;
    for (std::size_t i = 0; i < data->size(); ++i) {
        const auto& item = data->at(i);
        if (!item.is_object())
            return failure(ProviderError::Response, "embeddings response has an invalid item");
        auto at = static_cast<double>(i);
        if (const auto index = item.find("index"); index != item.end() && index->is_number())
            at = lapilli::json::js_number_value(*index);
        if (!lapilli::js_math::js_is_integer(at) || at < 0 || at >= static_cast<double>(count))
            continue;
        const auto embedding = item.find("embedding");
        if (embedding == item.end() || embedding->is_null()) continue;
        auto vector = numbers(*embedding);
        if (!vector) return Unexpected{vector.error()};
        vectors.at(static_cast<std::size_t>(at)) = std::move(*vector);
    }
    return vectors;
}

ProviderResult<Vectors> request_embeddings(const OpenAiEmbedderConfig& config,
                                           const std::string& url,
                                           std::span<const std::string> texts) {
    if (texts.empty()) return Vectors{};
    if (!lapilli::url::parse(url))
        return failure(ProviderError::Transport, "Failed to parse URL from " + url);
    Json body = {{"model", config.model}, {"input", Json::array()}};
    for (const auto& text : texts) body["input"].push_back(text);
    auto request = json_post(url, lapilli::json::stringify(body));
    if (config.api_key && !config.api_key->empty())
        request.headers.emplace_back("authorization", "Bearer " + *config.api_key);
    const auto response = [&] {
        const ExternalWait wait;
        return lapilli::http::try_fetch(request);
    }();
    if (!response) return failure(ProviderError::Transport, "fetch failed");
    if (!response->ok()) {
        const auto text = lapilli::text::sanitize_utf8(response->body);
        return failure(ProviderError::Transport,
                       "embeddings request failed: " + std::to_string(response->status) + " " +
                           std::string{reason(response->status)} + " " +
                           lapilli::text::js_slice(text, 0, 200));
    }
    const auto answer = parse_response(response->body);
    if (!answer) return failure(ProviderError::Response, answer.error());
    return collect(*answer, texts.size());
}
} // namespace

EmbeddingClient create_open_ai_embedder(const OpenAiEmbedderConfig& config) {
    auto url = config.base_url;
    while (url.ends_with('/')) url.pop_back();
    url += "/embeddings";
    return [config, url](std::span<const std::string> texts) {
        return request_embeddings(config, url, texts);
    };
}
} // namespace anatomia::providers
