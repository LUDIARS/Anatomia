// @spec 実 LLM / embedder（任意）
#include "providers/concordia_cost.hpp"

#include "common/external_wait.hpp"
#include "providers/http_post.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/process.hpp>
#include <lapilli/text.hpp>

#include <chrono>
#include <exception>
#include <filesystem>

namespace anatomia::providers {
namespace {
using lapilli::process::EnvList;

std::string setting(const EnvList& env, std::string_view name) {
    return lapilli::text::js_trim(lapilli::process::env_get(env, name).value_or(""));
}

std::string base_url(const EnvList& env) {
    auto direct = setting(env, "CONCORDIA_URL");
    if (!direct.empty()) {
        while (direct.ends_with('/')) direct.pop_back();
        return direct;
    }
    const auto host = setting(env, "CONCORDIA_HOST");
    const auto port = setting(env, "CONCORDIA_PORT");
    return "http://" + (host.empty() ? "127.0.0.1" : host) + ":" + (port.empty() ? "11111" : port);
}

std::filesystem::path queue_path(const EnvList& env) {
    const auto chosen = setting(env, "CONCORDIA_COST_ONESHOT_QUEUE");
    if (!chosen.empty()) return lapilli::fs::from_utf8(chosen);
    return std::filesystem::current_path() / "logs" / "cost-one-shot-queue.jsonl";
}

std::string_view status_name(ConcordiaCostOneShot::Status status) {
    using enum ConcordiaCostOneShot::Status;
    switch (status) {
        case Ok: return "ok";
        case Error: return "error";
        case Timeout: return "timeout";
        case Unknown: return "unknown";
    }
    return "unknown";
}

// JSON.stringify drops an undefined member and keeps an explicit null.
template <class T>
void put(Json& out, std::string_view name, const OptionalNullable<T>& value) {
    if (std::holds_alternative<std::nullptr_t>(value)) out[name] = nullptr;
    if (const auto* present = std::get_if<T>(&value)) out[name] = *present;
}

template <class T>
void put(Json& out, std::string_view name, const std::optional<T>& value) {
    if (value) out[name] = *value;
}

std::string encode(const ConcordiaCostOneShot& payload) {
    Json out = {
        {"service", payload.service}, {"provider", payload.provider}, {"command", payload.command}};
    put(out, "model", payload.model);
    put(out, "cwd", payload.cwd);
    out["prompt"] = payload.prompt;
    out["status"] = status_name(payload.status);
    put(out, "exit_code", payload.exit_code);
    put(out, "duration_ms", payload.duration_ms);
    put(out, "input_tokens", payload.input_tokens);
    put(out, "output_tokens", payload.output_tokens);
    put(out, "total_tokens", payload.total_tokens);
    put(out, "cost_usd", payload.cost_usd);
    put(out, "metadata", payload.metadata);
    return lapilli::json::stringify(out);
}
} // namespace

void report_concordia_cost_one_shot(const ConcordiaCostOneShot& payload) {
    try {
        const auto env = lapilli::process::current_environment();
        const auto line = encode(payload);
        // Node leaves this request running behind the answer. Here the caller waits, so a service
        // that does not answer must not hold it for long.
        auto request = json_post(base_url(env) + "/v1/cost/one-shots", line);
        request.connect_timeout = std::chrono::seconds{2};
        request.timeout = std::chrono::seconds{10};
        const auto response = [&] {
        const ExternalWait wait;
        return lapilli::http::try_fetch(request);
    }();
        if (response && response->ok()) return;
        lapilli::fs::append_file(queue_path(env), line + "\n");
    } catch (const std::exception&) {
        // Observability must never break the caller.
        return;
    }
}
} // namespace anatomia::providers
