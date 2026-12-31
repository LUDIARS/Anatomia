// @spec ドメインカード（LLM 蒸留）
#include "providers/anthropic_llm.hpp"

#include "cache/transcript.hpp"
#include "common/types.hpp"
#include "providers/contracts/anthropic_model.contract.hpp"
#include "providers/http_post.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/one_shot.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <locale>
#include <random>
#include <sstream>
#include <thread>
#include <utility>

namespace anatomia::providers {

const std::string_view card_distiller_system_prompt =
    "You are Anatomia's domain-card distiller. You receive a domain detection "
    "report (the domain name, its implementing functions, and any rule "
    "violations) and must summarise the domain canonically. Respond with ONLY a "
    "JSON object of the shape {\"summary\": string, \"rules\": string[], "
    "\"specRefs\": string[], \"complexity\": \"low\"|\"medium\"|\"high\"}. "
    "No prose, no markdown fences — JSON only.";

namespace {
using lapilli::http::ClientResponse;
using lapilli::process::EnvList;
using lapilli::text::js_trim;

constexpr double kDefaultMaxTokens = 1024;
constexpr int kMaxRetries = 2; // of @anthropic-ai/sdk

Unexpected<ProviderFailure> failure(ProviderError code, std::string message) {
    return Unexpected{ProviderFailure{code, std::move(message)}};
}

ProviderResult<std::string> resolve(std::optional<std::string_view> requested) {
    const auto model = requested.value_or("opus");
    std::string id;
    try {
        id = lapilli::one_shot::resolve_model(std::string{model},
                                              lapilli::one_shot::Provider::claude,
                                              lapilli::process::current_environment());
    } catch (const lapilli::one_shot::OneShotError& error) {
        return failure(ProviderError::Model, error.what());
    }
    if (id.starts_with("claude-")) return id;
    return failure(ProviderError::Model,
                   "Anthropic SDK requires a model ID for \"" + std::string{model} +
                       "\". Configure the Concordia role map or set ANATOMIA_LLM_MODEL to an "
                       "explicit ID.");
}

bool header_name(std::string_view name) {
    constexpr std::string_view kToken =
        "!#$%&'*+-.^_`|~0123456789abcdefghijklmnopqrstuvwxyz"
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    return !name.empty() && name.find_first_not_of(kToken) == std::string_view::npos;
}

// "Name: value" lines, with later sources replacing earlier ones like the SDK's header merge.
std::optional<ProviderFailure> add_custom_headers(lapilli::http::Headers& headers,
                                                  std::string_view lines) {
    for (const auto& line : lapilli::text::js_split(lines, "\n")) {
        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        const auto name = js_trim(std::string_view{line}.substr(0, colon));
        if (!header_name(name))
            return ProviderFailure{ProviderError::Configuration,
                                   "Headers.delete: \"" + name + "\" is an invalid header name."};
        std::erase_if(headers, [&](const auto& header) {
            return lapilli::text::ascii_iequals(header.first, name);
        });
        headers.emplace_back(name, js_trim(std::string_view{line}.substr(colon + 1)));
    }
    return std::nullopt;
}

ProviderResult<lapilli::http::ClientRequest> message_request(const EnvList& env,
                                                             std::string_view api_key,
                                                             std::string body) {
    const auto setting = [&](std::string_view name) {
        return js_trim(lapilli::process::env_get(env, name).value_or(""));
    };
    auto url = setting("ANTHROPIC_BASE_URL");
    if (url.empty()) url = "https://api.anthropic.com";
    url += url.ends_with('/') ? "v1/messages" : "/v1/messages";
    auto request = json_post(std::move(url), std::move(body));
    request.headers.emplace_back("anthropic-version", "2023-06-01");
    request.headers.emplace_back("x-api-key", api_key);
    if (const auto token = setting("ANTHROPIC_AUTH_TOKEN"); !token.empty())
        request.headers.emplace_back("authorization", "Bearer " + token);
    if (auto problem = add_custom_headers(request.headers, setting("ANTHROPIC_CUSTOM_HEADERS")))
        return Unexpected{std::move(*problem)};
    return request;
}

bool should_retry(const ClientResponse& response) {
    const auto advice = response.header("x-should-retry").value_or("");
    if (advice == "true" || advice == "false") return advice == "true";
    return response.status == 408 || response.status == 409 || response.status == 429 ||
           response.status >= 500;
}

// parseFloat: the longest numeric prefix, NaN without one.
double parse_float(std::string_view raw) {
    const auto text = lapilli::text::js_trim_start(raw);
    for (auto end = text.size(); end > 0; --end) {
        const auto prefix = std::string_view{text}.substr(0, end);
        if (prefix.find_first_not_of("0123456789+-.eE") != prefix.npos) continue;
        const auto value = lapilli::js_math::js_to_number(prefix);
        if (!std::isnan(value)) return value;
    }
    return std::nan("");
}

// Milliseconds until an HTTP date. Unreadable dates retry at once, as setTimeout(NaN) does.
double until(const std::string& date) {
    std::tm parts{};
    std::istringstream stream{date};
    stream.imbue(std::locale::classic());
    stream >> std::get_time(&parts, "%a, %d %b %Y %H:%M:%S");
    if (stream.fail()) return 0;
    using namespace std::chrono;
    const auto day =
        sys_days{year{parts.tm_year + 1900} / month{static_cast<unsigned>(parts.tm_mon + 1)} /
                 std::chrono::day{static_cast<unsigned>(parts.tm_mday)}};
    const auto time = day + hours{parts.tm_hour} + minutes{parts.tm_min} + seconds{parts.tm_sec};
    return static_cast<double>(duration_cast<milliseconds>(time - system_clock::now()).count());
}

double retry_delay(const ClientResponse* response, int retry) {
    double wait = 0;
    bool advised = false;
    if (response) {
        const auto millis = parse_float(response->header("retry-after-ms").value_or(""));
        if (!std::isnan(millis)) {
            wait = millis;
            advised = true;
        }
        const auto after = response->header("retry-after").value_or("");
        if (!after.empty() && wait == 0) {
            const auto count = parse_float(after);
            wait = std::isnan(count) ? until(after) : count * 1000;
            advised = true;
        }
    }
    if (advised) return wait;
    // Exponential backoff from half a second, less up to a quarter of jitter.
    std::random_device source;
    std::uniform_real_distribution<double> jitter{0.75, 1.0};
    return 500 * std::pow(2.0, retry) * jitter(source);
}

void pause(double millis) {
    // A delay beyond the 32-bit timer range fires immediately in Node.
    if (!(millis > 0) || millis > 2147483647.0) return;
    std::this_thread::sleep_for(std::chrono::milliseconds{static_cast<long long>(millis)});
}

// JavaScript truthiness of a parsed JSON value.
bool truthy(const Json& value) {
    if (value.is_null()) return false;
    if (value.is_boolean()) return value.get<bool>();
    if (value.is_number()) return lapilli::json::js_number_value(value) != 0;
    if (value.is_string()) return !value.get_ref<const std::string&>().empty();
    return true;
}

// The message of the SDK's APIError: a top-level message, else the whole body.
std::string status_message(const ClientResponse& response) {
    const auto status = std::to_string(response.status);
    const auto text = lapilli::text::sanitize_utf8(response.body);
    std::string detail = text;
    try {
        const auto error = parse_response(text);
        if (truthy(error)) {
            const auto message =
                error.is_object() ? error.value("message", Json(nullptr)) : Json(nullptr);
            if (!truthy(message))
                detail = lapilli::json::stringify(error);
            else
                detail = message.is_string() ? message.get<std::string>()
                                             : lapilli::json::stringify(message);
        }
    } catch (const lapilli::json::JsonError&) {
        detail = text;
    }
    return detail.empty() ? status + " status code (no body)" : status + " " + detail;
}

ProviderResult<ClientResponse> post_message(const lapilli::http::ClientRequest& request) {
    for (int retry = 0;; ++retry) {
        lapilli::http::FetchFailure problem;
        auto response = lapilli::http::try_fetch(request, &problem);
        if (response && response->ok()) return std::move(*response);
        const bool last = retry == kMaxRetries;
        if (!response) {
            const bool late = problem.kind == lapilli::http::FetchErrorKind::timeout;
            if (last)
                return failure(ProviderError::Transport,
                               late ? "Request timed out." : "Connection error.");
        } else if (last || !should_retry(*response)) {
            return failure(ProviderError::Transport, status_message(*response));
        }
        pause(retry_delay(response ? &*response : nullptr, retry));
    }
}

cache::LlmUsage usage_of(const Json& message) {
    const auto usage = message.is_object() ? message.value("usage", Json(nullptr)) : Json(nullptr);
    const auto count = [&](const char* name) -> double {
        if (!usage.is_object()) return 0;
        const auto found = usage.find(name);
        return found != usage.end() && found->is_number() ? lapilli::json::js_number_value(*found)
                                                          : 0;
    };
    return {.input_tokens = count("input_tokens"),
            .output_tokens = count("output_tokens"),
            .cache_read_tokens = count("cache_read_input_tokens"),
            .cache_creation_tokens = count("cache_creation_input_tokens")};
}

// Reading a property of nothing is a TypeError in Node, which the callers report as is.
Unexpected<ProviderFailure> unreadable(std::string_view value, std::string_view property) {
    return failure(ProviderError::Response, "Cannot read properties of " + std::string{value} +
                                                " (reading '" + std::string{property} + "')");
}

ProviderResult<std::string> text_of(const Json& message) {
    if (!message.is_object() || !message.contains("content"))
        return unreadable("undefined", "filter");
    const auto& content = message.at("content");
    if (content.is_null()) return unreadable("null", "filter");
    if (!content.is_array())
        return failure(ProviderError::Response, "res.content.filter is not a function");
    std::string text;
    for (const auto& block : content) {
        if (block.is_null()) return unreadable("null", "type");
        if (!block.is_object()) continue;
        const auto kind = block.find("type");
        const auto part = block.find("text");
        if (kind != block.end() && *kind == "text" && part != block.end() && part->is_string())
            text += part->get_ref<const std::string&>();
    }
    return text;
}

// The SDK parses only JSON media types. Any other body is a string without properties.
bool holds_json(const ClientResponse& response) {
    const auto type = response.header("content-type").value_or("");
    const auto media = js_trim(std::string_view{type}.substr(0, type.find(';')));
    return media.contains("application/json") || media.ends_with("+json");
}

ProviderResult<std::string> read_message(const AnthropicLlmConfig& config,
                                         const ClientResponse& response) {
    if (response.status == 204) return unreadable("null", "usage");
    Json message;
    if (holds_json(response)) {
        if (response.header("content-length") == "0") return unreadable("undefined", "usage");
        message = parse_response(response.body);
        if (message.is_null()) return unreadable("null", "usage");
    }
    if (config.on_usage) config.on_usage(usage_of(message));
    return text_of(message);
}

ProviderResult<std::string> complete(const AnthropicLlmConfig& config, const std::string& model,
                                     std::string_view prompt) {
    const double max_tokens = config.max_tokens.value_or(kDefaultMaxTokens);
    // The SDK refuses a plain request whose worst case exceeds ten minutes at 128k tokens an hour.
    if (3600.0 * 1000.0 * max_tokens / 128000.0 > 600000.0)
        return failure(ProviderError::Configuration,
                       "Streaming is required for operations that may take longer than 10 minutes. "
                       "See https://github.com/anthropics/anthropic-sdk-typescript#long-requests "
                       "for more details");
    const Json body = {
        {"model", model},
        {"max_tokens", max_tokens},
        {"system", card_distiller_system_prompt},
        {"messages", Json::array({Json{{"role", "user"}, {"content", prompt}}})},
    };
    const auto request = message_request(lapilli::process::current_environment(), config.api_key,
                                         lapilli::json::stringify(body));
    if (!request) return Unexpected{request.error()};
    const auto response = post_message(*request);
    if (!response) return Unexpected{response.error()};
    try {
        return read_message(config, *response);
    } catch (const lapilli::json::JsonError& error) {
        return failure(ProviderError::Response, error.what());
    }
}
} // namespace

ProviderResult<std::string> resolve_anthropic_model(std::string_view model) {
    static const auto observed = contract(resolve, {.pre = {},
                                                    .post = AnthropicModelContract::post,
                                                    .contract_id = "C-3",
                                                    .id = "70c8087b",
                                                    .where = "src/providers/anthropic-llm.ts:51"});
    return observed(model);
}

ProviderResult<LLMClient> create_anthropic_llm(const AnthropicLlmConfig& config) {
    auto model = resolve_anthropic_model(config.model ? std::string_view{*config.model} : "opus");
    if (!model) return Unexpected{model.error()};
    return LLMClient{[config, model = std::move(*model)](std::string_view prompt) {
        return complete(config, model, prompt);
    }};
}
} // namespace anatomia::providers
