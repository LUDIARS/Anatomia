// @spec ドメインカード（LLM 蒸留）
#include "providers/claude_cli_llm.hpp"

#include "cache/transcript.hpp"
#include "common/external_wait.hpp"
#include "providers/anthropic_llm.hpp"
#include "providers/concordia_cost.hpp"
#include "providers/http_post.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/one_shot.hpp>
#include <lapilli/text.hpp>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <utility>

namespace anatomia::providers {
namespace {
namespace one_shot = lapilli::one_shot;
using lapilli::text::js_trim;

// Fully resolved settings, shared by every call of one client.
struct Command {
    std::string bin;
    std::vector<std::string> args;
    std::string model;
    double timeout_ms = 0;
    UsageHook on_usage;
};

struct Envelope {
    std::string result;
    cache::LlmUsage usage;
};

Unexpected<ProviderFailure> failure(ProviderError code, std::string message) {
    return Unexpected{ProviderFailure{code, std::move(message)}};
}

std::string excerpt(std::string_view label, std::string_view text) {
    return std::string{label} + ": " + lapilli::text::js_slice(text, 0, 200);
}

// The terminal {type:"result"} event of the array form, or the bare object.
const Json* result_event(const Json& parsed) {
    const auto is_result = [](const Json& event) {
        if (!event.is_object()) return false;
        const auto type = event.find("type");
        return type != event.end() && *type == "result";
    };
    if (parsed.is_array()) {
        for (auto i = parsed.size(); i > 0; --i)
            if (is_result(parsed.at(i - 1))) return &parsed.at(i - 1);
        return nullptr;
    }
    if (is_result(parsed)) return &parsed;
    if (!parsed.is_object()) return nullptr;
    const auto text = parsed.find("result");
    return text != parsed.end() && text->is_string() ? &parsed : nullptr;
}

bool unsuccessful(const Json& event) {
    const auto flag = event.find("is_error");
    if (flag != event.end() && flag->is_boolean() && flag->get<bool>()) return true;
    const auto subtype = event.find("subtype");
    if (subtype == event.end() || subtype->is_null() || *subtype == "" || *subtype == false ||
        *subtype == 0)
        return false;
    return *subtype != "success";
}

cache::LlmUsage usage_of(const Json& event) {
    const auto usage = event.value("usage", Json(nullptr));
    const auto count = [&](const char* name) -> double {
        if (!usage.is_object()) return 0;
        const auto found = usage.find(name);
        if (found == usage.end() || !found->is_number()) return 0;
        const auto value = lapilli::json::js_number_value(*found);
        return std::isfinite(value) ? value : 0;
    };
    return {.input_tokens = count("input_tokens"),
            .output_tokens = count("output_tokens"),
            .cache_read_tokens = count("cache_read_input_tokens"),
            .cache_creation_tokens = count("cache_creation_input_tokens")};
}

ProviderResult<Envelope> parse_envelope(const std::string& stdout_text) {
    const auto parsed = parse_json(stdout_text);
    if (!parsed)
        return failure(ProviderError::Response,
                       excerpt("claude CLI returned non-JSON output", stdout_text));
    const auto* const event = result_event(*parsed);
    if (!event)
        return failure(ProviderError::Response,
                       excerpt("claude CLI output has no {type:\"result\"} event", stdout_text));
    if (unsuccessful(*event))
        return failure(ProviderError::Response,
                       excerpt("claude CLI reported a non-success result", stdout_text));
    const auto text = event->find("result");
    if (text == event->end() || !text->is_string())
        return failure(ProviderError::Response,
                       excerpt("claude CLI result event missing string \"result\"", stdout_text));
    return Envelope{text->get<std::string>(), usage_of(*event)};
}

// Feed the prompt on stdin. A deadline, a failed start and a nonzero exit are all errors.
ProviderResult<std::string> run_claude(const Command& command, std::string_view prompt) {
    one_shot::Launch launch;
    try {
        launch = one_shot::prepare(command.bin, command.args,
                                   {.policy = one_shot::Policy::allow_node_entry,
                                    .env = std::nullopt,
                                    .lookup = std::nullopt});
    } catch (const std::exception& error) {
        return failure(ProviderError::Process, error.what());
    }
    one_shot::RunOptions options;
    options.timeout = std::chrono::milliseconds{
        command.timeout_ms > 0 ? static_cast<long long>(std::ceil(command.timeout_ms)) : 0};
    options.max_stdout = kMaxText;
    options.max_stderr = kMaxText;
    options.stderr_tail_only = false;
    const auto result = [&] {
        const ExternalWait wait;
        return one_shot::run(launch, prompt, options);
    }();
    if (result.spawn_error)
        return failure(ProviderError::Process, "claude CLI failed to spawn (bin=\"" + command.bin +
                                                   "\"): spawn " + launch.file + " " +
                                                   result.spawn_error->errno_name);
    if (result.timed_out)
        return failure(ProviderError::Process,
                       "claude CLI exceeded its " +
                           lapilli::json::number_to_js_string(command.timeout_ms) +
                           "ms budget and was killed");
    auto output = lapilli::text::sanitize_utf8(result.out);
    if (result.ok()) return output;
    auto detail = js_trim(lapilli::text::sanitize_utf8(result.err));
    if (detail.empty()) detail = js_trim(output);
    return failure(ProviderError::Process,
                   "claude CLI exited " +
                       (result.signal ? "null" : std::to_string(result.exit_code)) + ": " + detail);
}

void report_cost(const Command& command, std::string_view prompt, const cache::LlmUsage& usage,
                 std::chrono::milliseconds elapsed) {
    ConcordiaCostOneShot cost;
    cost.service = "anatomia";
    cost.provider = "claude";
    cost.command = command.bin + " -p --output-format json";
    cost.model = command.model;
    cost.cwd = lapilli::fs::to_utf8(std::filesystem::current_path());
    cost.prompt = prompt;
    cost.status = ConcordiaCostOneShot::Status::Ok;
    cost.exit_code = 0.0;
    cost.duration_ms = static_cast<double>(elapsed.count());
    cost.input_tokens = usage.input_tokens;
    cost.output_tokens = usage.output_tokens;
    cost.total_tokens = usage.input_tokens + usage.output_tokens;
    cost.metadata = Json{{"cacheReadTokens", usage.cache_read_tokens},
                         {"cacheCreationTokens", usage.cache_creation_tokens}};
    report_concordia_cost_one_shot(cost);
}

ProviderResult<std::string> complete(const Command& command, std::string_view prompt) {
    using std::chrono::steady_clock;
    const auto started = steady_clock::now();
    const auto output = run_claude(command, prompt);
    if (!output) return Unexpected{output.error()};
    auto envelope = parse_envelope(*output);
    if (!envelope) return Unexpected{envelope.error()};
    if (command.on_usage) command.on_usage(envelope->usage);
    report_cost(
        command, prompt, envelope->usage,
        std::chrono::duration_cast<std::chrono::milliseconds>(steady_clock::now() - started));
    return std::move(envelope->result);
}
} // namespace

ProviderResult<LLMClient> create_claude_cli_llm(const ClaudeCliLlmConfig& config) {
    Command command;
    try {
        command.model =
            one_shot::resolve_model(config.model.value_or("opus"), one_shot::Provider::claude,
                                    lapilli::process::current_environment());
    } catch (const one_shot::OneShotError& error) {
        return failure(ProviderError::Model, error.what());
    }
    command.bin = config.bin.value_or("claude");
    command.args = config.bin_args.value_or(std::vector<std::string>{});
    command.args.insert(
        command.args.end(),
        {"-p", "--output-format", "json", "--model", command.model, "--append-system-prompt",
         config.system_prompt.value_or(std::string{card_distiller_system_prompt})});
    command.timeout_ms = config.timeout_ms.value_or(0);
    command.on_usage = config.on_usage;
    return LLMClient{[command = std::move(command)](std::string_view prompt) {
        return complete(command, prompt);
    }};
}
} // namespace anatomia::providers
