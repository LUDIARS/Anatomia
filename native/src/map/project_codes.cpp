#include "map/project_codes.hpp"

#include "common/external_wait.hpp"
#include "map/detail.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/http/client.hpp>
#include <lapilli/json.hpp>
#include <lapilli/process.hpp>
#include <lapilli/text.hpp>
#include <lapilli/url.hpp>

#include <algorithm>
#include <chrono>

namespace anatomia::map {
namespace {
using lapilli::Json;
constexpr double kFetchTimeoutMs = 1500;
constexpr std::string_view kNotConfigured =
    "Concordia endpoint is not configured by Excubitor (CONCORDIA_URL)";

bool by_id(const ProjectCode& a, const ProjectCode& b) { return detail::compare(a.id, b.id) < 0; }

std::string trimmed(const std::optional<std::string>& value) {
    return value ? lapilli::text::js_trim(*value) : std::string{};
}

std::optional<std::string> resolve_url(const ProjectCodesOptions& options) {
    const auto explicit_url = trimmed(options.url);
    auto base = explicit_url;
    if (base.empty())
        base = trimmed(options.env ? options.env->get_copy("CONCORDIA_URL")
                                   : lapilli::process::env_get(
                                         lapilli::process::current_environment(), "CONCORDIA_URL"));
    if (base.empty()) return std::nullopt;
    auto url = lapilli::url::parse(base);
    if (explicit_url.empty()) {
        while (base.ends_with('/')) base.pop_back();
        url = lapilli::url::parse(base + "/");
        if (url) url = url->resolve(kProjectCodesPath);
    }
    if (!url || (url->protocol != "http:" && url->protocol != "https:")) return std::nullopt;
    return url->href();
}

Expected<RosterResponse, RosterFailure> request(std::string_view url, double timeout_ms) {
    lapilli::http::ClientRequest request;
    request.url = url;
    request.redirect = lapilli::http::RedirectMode::follow;
    request.max_redirects = 20;
    request.timeout = std::chrono::milliseconds{static_cast<long long>(std::max(1.0, timeout_ms))};
    request.connect_timeout = request.timeout;
    lapilli::http::FetchFailure failure;
    const auto response = [&] {
        const ExternalWait wait;
        return lapilli::http::try_fetch(request, &failure);
    }();
    if (response) return RosterResponse{response->status, response->body};
    return Unexpected{RosterFailure{
        failure.kind == lapilli::http::FetchErrorKind::timeout ? "AbortError" : "TypeError"}};
}

std::vector<ProjectCode> parse_codes(const Json& payload) {
    const auto field = [](const Json& row, const char* key) {
        return row.is_object() && row.contains(key) ? row.at(key) : Json(nullptr);
    };
    const auto text = [&](const Json& row, const char* key) -> std::optional<std::string> {
        const auto value = field(row, key);
        if (!value.is_string()) return std::nullopt;
        return lapilli::text::js_trim(value.get<std::string>());
    };
    auto list = payload.is_array() ? payload : field(payload, "projects");
    if (list.is_null()) list = field(payload, "codes");
    std::vector<ProjectCode> out;
    if (!list.is_array()) return out;
    for (const auto& row : list) {
        auto name = text(row, "name").value_or("");
        if (name.empty()) continue;
        auto code = text(row, "code");
        if (!code) code = text(row, "short");
        auto id = text(row, "id").value_or("");
        if (id.empty()) id = detail::text_value(js::to_lower(name));
        out.push_back({std::move(id), std::move(name), std::move(code).value_or("")});
    }
    std::ranges::stable_sort(out, by_id);
    return out;
}

// The reason reaches the read-only map API. Keep it free of URLs and credentials.
ProjectRoster unavailable(std::string reason) { return {{}, std::move(reason)}; }

ProjectRoster fetch(const ProjectCodesOptions& options) {
    const auto url = resolve_url(options);
    if (!url) return unavailable(std::string{kNotConfigured});
    const auto timeout = options.timeout_ms.value_or(kFetchTimeoutMs);
    const auto response =
        options.fetch_impl ? options.fetch_impl(*url, timeout) : request(*url, timeout);
    if (!response)
        return unavailable("project-codes request failed (" + response.error().name + ")");
    if (response->status < 200 || response->status > 299)
        return unavailable("project-codes " + std::to_string(response->status));
    // Response.json() skips a byte order mark, unlike JSON.parse.
    std::string_view body = response->body;
    if (body.starts_with("\xEF\xBB\xBF")) body.remove_prefix(3);
    const auto payload = detail::parse_json(body);
    if (!payload) return unavailable("project-codes request failed (SyntaxError)");
    return {parse_codes(*payload), std::nullopt};
}
} // namespace

MapResult<std::optional<std::string>> resolve_project_codes_url(
    const ProjectCodesOptions& options) noexcept {
    return detail::checked(resolve_url, options);
}
MapResult<ProjectRoster> fetch_project_codes(const ProjectCodesOptions& options) noexcept {
    return detail::checked(fetch, options);
}
MapResult<std::vector<ProjectCode>> parse_project_codes(const Json& payload) noexcept {
    return detail::checked(parse_codes, payload);
}
MapResult<std::string> project_codes_key(const ProjectRoster& roster) noexcept {
    return detail::checked([&] {
        std::string payload = "unavailable";
        if (!roster.error || roster.error->empty()) {
            auto codes = roster.codes;
            std::ranges::stable_sort(codes, by_id);
            auto rows = Json::array();
            for (const auto& code : codes)
                rows.push_back(Json::array({code.id, code.name, code.code}));
            payload = lapilli::json::stringify(rows);
        }
        return lapilli::crypto::sha256_hex(payload).substr(0, 16);
    });
}
} // namespace anatomia::map
