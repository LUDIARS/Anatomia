// @spec 実 LLM / embedder（任意）
#include "cache/transcript.hpp"
#include "providers/concordia_cost.hpp"
#include "providers/index.hpp"
#include "support.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::providers::test {
namespace {
const Json& oracle() {
    static const auto data = lapilli::json::parse_strict(
        lapilli::fs::read_file_or_throw("golden/09/providers.json", lapilli::unlimited));
    return data;
}

// Keep the model roles independent of the machine that runs the tests.
Json isolated(const obs::test::Scratch& scratch, Json variables = Json::object()) {
    variables["LUDIARS_MODEL_ROLES_FILE"] = lapilli::fs::to_utf8(scratch.root / "missing.json");
    variables["VESTIGIUM_LOGS_DIR"] = lapilli::fs::to_utf8(scratch.root / "logs");
    return variables;
}

template <class T, class Encode>
Json outcome(const ProviderResult<T>& result, Encode encode) {
    if (!result) return {{"error", result.error().message}};
    return {{"value", encode(*result)}};
}

Json text_outcome(const ProviderResult<std::string>& result) {
    return outcome(result, [](const auto& text) { return Json(text); });
}

Json description(const Providers& providers) {
    return {{"llm", providers.llm_model_id},
            {"embed", providers.embed_model_id},
            {"text", providers.describe()}};
}

void check_same(const Json& actual, const Json& expected) {
    LAPILLI_CHECK_EQ(lapilli::json::stringify(actual), lapilli::json::stringify(expected));
}

void replace_all(std::string& text, const std::string& from, std::string_view to) {
    for (auto at = text.find(from); at != text.npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
}

std::string_view backend_name(LlmBackend backend) {
    if (backend == LlmBackend::Anthropic) return "anthropic";
    return backend == LlmBackend::ClaudeCli ? "claude-cli" : "stub";
}

ProviderConfig config_of(const Json& value) {
    ProviderConfig config;
    const auto text = [&](const char* name, std::optional<std::string>& field) {
        if (value.contains(name)) field = value.at(name).get<std::string>();
    };
    for (const auto backend : {LlmBackend::Anthropic, LlmBackend::ClaudeCli, LlmBackend::Stub})
        if (value.value("llmBackend", "") == backend_name(backend)) config.llm_backend = backend;
    text("anthropicApiKey", config.anthropic_api_key);
    text("llmModel", config.llm_model);
    text("embedBaseUrl", config.embed_base_url);
    text("embedModel", config.embed_model);
    if (value.contains("embedDim")) config.embed_dim = value.at("embedDim").get<double>();
    return config;
}

Json encode(const ProviderConfig& config) {
    Json value = Json::object();
    const auto put = [&](const char* name, const auto& field) {
        if (field) value[name] = *field;
    };
    if (config.llm_backend) value["llmBackend"] = backend_name(*config.llm_backend);
    put("anthropicApiKey", config.anthropic_api_key);
    put("llmModel", config.llm_model);
    put("claudeBin", config.claude_bin);
    put("embedBaseUrl", config.embed_base_url);
    put("embedApiKey", config.embed_api_key);
    put("embedModel", config.embed_model);
    put("embedDim", config.embed_dim);
    return value;
}

constexpr auto kHashEmbedder = "The offline embedder reproduces every vector and dimension rule";
LAPILLI_TEST(kHashEmbedder) {
    const auto texts = oracle().at("hash").at("texts").get<std::vector<std::string>>();
    for (const auto& sample : oracle().at("hash").at("cases")) {
        const auto embed = sample.contains("dim")
                               ? create_hash_embedder(sample.at("dim").get<double>())
                               : create_hash_embedder();
        const auto actual = outcome(embed(texts), [](const auto& vectors) {
            Json values = Json::array();
            for (const auto& vector : vectors) {
                Json counts = Json::array();
                for (std::size_t i = 0; i < vector.size(); ++i)
                    if (vector.at(i) != 0) counts.push_back(Json::array({i, vector.at(i)}));
                values.push_back({{"size", vector.size()}, {"counts", std::move(counts)}});
            }
            return values;
        });
        check_same(actual, sample.at("expected"));
        LAPILLI_CHECK(embed({}).value().empty());
    }
}

constexpr auto kSelection = "Configuration selects the clients, or fails with the same diagnostic";
LAPILLI_TEST(kSelection) {
    const obs::test::Scratch scratch;
    {
        const Environment environment(isolated(scratch));
        for (const auto& sample : oracle().at("configs"))
            check_same(outcome(resolve_providers(config_of(sample.at("config"))), description),
                       sample.at("expected"));
        for (const auto& sample : oracle().at("stub")) {
            const auto stub = resolve_providers(config_of({{"llmBackend", "stub"}}));
            LAPILLI_CHECK(stub.has_value());
            LAPILLI_CHECK_EQ(stub->llm(sample.at("prompt").get<std::string>()).value(),
                             sample.at("expected").get<std::string>());
        }
    }
    for (const auto& sample : oracle().at("environments")) {
        const Environment environment(isolated(scratch, sample.at("env")));
        const auto& expected = sample.at("expected");
        check_same(outcome(env_config(), encode), expected.at("config"));
        check_same(outcome(resolve_providers(), description), expected.at("resolved"));
    }
}

constexpr auto kModelContract = "Each resolved SDK model leaves one observation in the log";
LAPILLI_TEST(kModelContract) {
    const obs::test::Scratch scratch;
    const Environment environment(isolated(scratch));
    LAPILLI_CHECK_EQ(resolve_anthropic_model("claude-pinned").value(), "claude-pinned");
    LAPILLI_CHECK(!resolve_anthropic_model("opus"));
    const auto log = lapilli::fs::read_file_or_throw(scratch.root / "logs/contracts.jsonl", 4096);
    LAPILLI_CHECK_EQ(std::ranges::count(log, '\n'), 1);
    const auto event = lapilli::json::parse(log);
    LAPILLI_CHECK_EQ(event.at("msg"), "contract observed");
    LAPILLI_CHECK_EQ(event.at("ctx").at("contract"), "C-3");
    LAPILLI_CHECK_EQ(event.at("ctx").at("id"), "70c8087b");
}

constexpr auto kEmbeddings = "Embedding requests, replies and failures match over real HTTP";
LAPILLI_TEST(kEmbeddings) {
    for (const auto& sample : oracle().at("embeddings")) {
        const ReplayServer server(sample.at("replies"));
        OpenAiEmbedderConfig config{
            .base_url = server.base() + sample.at("path").get<std::string>(),
            .model = "model",
            .api_key = {}};
        if (sample.contains("key")) config.api_key = sample.at("key").get<std::string>();
        const auto result =
            create_open_ai_embedder(config)(sample.at("input").get<std::vector<std::string>>());
        check_same(outcome(result, [](const auto& vectors) { return Json(vectors); }),
                   sample.at("expected"));
        LAPILLI_CHECK_EQ(server.requests(), sample.at("requests"));
    }
}

constexpr auto kBrokenEmbeddings = "Broken embedding servers fail instead of yielding vectors";
LAPILLI_TEST(kBrokenEmbeddings) {
    const std::vector<std::string> texts{"a"};
    const auto ask = [&](std::string body) {
        const ReplayServer server(Json::array({{{"status", 200}, {"body", std::move(body)}}}));
        return create_open_ai_embedder({.base_url = server.base(), .model = "m", .api_key = {}})(
            texts);
    };
    for (const auto* body :
         {"<html>", "null", R"({"data":[null]})", R"({"data":[{"embedding":"AAAA"}]})",
          R"({"data":[{"embedding":["1"]}]})"}) {
        const auto result = ask(body);
        LAPILLI_CHECK(!result);
        LAPILLI_CHECK(result.error().code == ProviderError::Response);
    }
    // A position that the server omits, or puts out of range, has no direction at all.
    LAPILLI_CHECK(ask(R"({"data":[{"embedding":[1],"index":9}]})").value().at(0).empty());
    std::string closed;
    {
        const ReplayServer server(Json::array());
        closed = server.base();
    }
    const auto refused =
        create_open_ai_embedder({.base_url = closed, .model = "m", .api_key = {}})(texts);
    LAPILLI_CHECK(!refused);
    LAPILLI_CHECK_EQ(refused.error().message, "fetch failed");
    const auto invalid =
        create_open_ai_embedder({.base_url = "::", .model = "m", .api_key = {}})(texts);
    LAPILLI_CHECK_EQ(invalid.error().message, "Failed to parse URL from ::/embeddings");
}

constexpr auto kCost = "Cost reports keep absent and null members apart";
LAPILLI_TEST(kCost) {
    const obs::test::Scratch scratch;
    ConcordiaCostOneShot plain;
    plain.service = "s";
    plain.provider = "p";
    plain.command = "c";
    plain.prompt = "x";
    auto full = plain;
    full.model = nullptr;
    full.cwd = nullptr;
    full.prompt = "日本語";
    full.status = ConcordiaCostOneShot::Status::Error;
    full.exit_code = nullptr;
    full.duration_ms = nullptr;
    full.input_tokens = 0;
    full.output_tokens = 1.5;
    full.total_tokens = 2;
    full.cost_usd = 1e-7;
    full.metadata = Json{{"b", 1}, {"a", Json::array({nullptr})}};
    std::size_t index = 0;
    for (const auto* payload : {&plain, &full}) {
        const ReplayServer server(Json::array({{{"status", 200}, {"body", "{}"}}}));
        const Environment environment(isolated(scratch, {{"CONCORDIA_URL", server.base()}}));
        report_concordia_cost_one_shot(*payload);
        LAPILLI_CHECK_EQ(server.requests(), oracle().at("costs").at(index++).at("requests"));
    }
}

const Json& exchanges() {
    static const auto data = lapilli::json::parse_strict(
        lapilli::fs::read_file_or_throw("golden/09/anthropic.json", lapilli::unlimited));
    return data;
}

Json usage_json(const cache::LlmUsage& usage) {
    return {{"inputTokens", usage.input_tokens},
            {"outputTokens", usage.output_tokens},
            {"cacheReadTokens", usage.cache_read_tokens},
            {"cacheCreationTokens", usage.cache_creation_tokens}};
}

// The recording keeps the headers that the SDK is responsible for.
Json watched(const Json& requests) {
    Json rows = Json::array();
    for (const auto& request : requests) {
        Json headers = Json::object();
        for (const auto* name : {"authorization", "x-api-key", "anthropic-version", "x-extra"})
            if (request.contains(name)) headers[name] = request.at(name);
        headers["content-type"] = request.at("type");
        rows.push_back({{"method", request.at("method")},
                        {"path", request.at("path")},
                        {"headers", std::move(headers)},
                        {"body", request.at("body")}});
    }
    return rows;
}

constexpr auto kMessages = "Every exchange with the Messages API goes as it does with the SDK";
LAPILLI_TEST(kMessages) {
    for (const auto& sample : exchanges()) {
        const obs::test::Scratch scratch;
        const ReplayServer server(sample.at("replies"));
        auto variables = sample.at("env");
        variables["ANTHROPIC_BASE_URL"] = " " + server.base() + "/ ";
        const Environment environment(isolated(scratch, std::move(variables)));
        Json usage = Json::array();
        std::optional<double> max_tokens;
        if (sample.contains("maxTokens")) max_tokens = sample.at("maxTokens").get<double>();
        const auto client = create_anthropic_llm(
            {.api_key = "key",
             .model = "claude-pinned",
             .max_tokens = max_tokens,
             .on_usage = [&](const auto& counts) { usage.push_back(usage_json(counts)); }});
        LAPILLI_CHECK(client.has_value());
        const auto result = (*client)(sample.at("prompt").get<std::string>());
        const auto name = sample.at("name").get<std::string>() + ": ";
        const auto text = [&](const Json& value) { return name + lapilli::json::stringify(value); };
        LAPILLI_CHECK_EQ(text(text_outcome(result)), text(sample.at("result")));
        LAPILLI_CHECK_EQ(text(usage), text(sample.at("usage")));
        LAPILLI_CHECK_EQ(text(watched(server.requests())), text(sample.at("requests")));
    }
}

#ifndef _WIN32
// The recorded script, which stands in for the claude CLI.
std::string script(const Json& sample) {
    const auto sleep = std::to_string(sample.at("sleep").get<int>());
    return "#!/bin/sh\nhere=$(dirname \"$0\")\ncat > \"$here/stdin\"\n"
           "for arg in \"$@\"; do printf '%s\\n' \"$arg\"; done > \"$here/argv\"\n"
           "printf '%s' \"$ANTHROPIC_API_KEY$CLAUDECODE$ANTHROPIC_BASE_URL\" > \"$here/leaked\"\n"
           "[ " +
           sleep + " = 0 ] || exec sleep " + sleep +
           "\ncat \"$here/stdout\"\ncat \"$here/stderr\" >&2\nexit " +
           std::to_string(sample.at("code").get<int>()) + "\n";
}

Json scrub(std::string_view text, const std::string& box) {
    auto payload = lapilli::json::parse(text);
    LAPILLI_CHECK(payload.at("duration_ms").get<double>() >= 0);
    payload["duration_ms"] = 0;
    payload["cwd"] = "<cwd>";
    auto command = payload.at("command").get<std::string>();
    replace_all(command, box, "<box>");
    payload["command"] = command;
    return payload;
}

void check_cli(const Json& sample) {
    const obs::test::Scratch scratch;
    const auto box = lapilli::fs::to_utf8(scratch.root);
    if (!sample.at("missing").get<bool>()) {
        for (const auto* name : {"stdout", "stderr"})
            lapilli::fs::write_file(scratch.root / name, sample.at(name).get<std::string>());
        lapilli::fs::write_file(scratch.root / "claude", script(sample));
        std::filesystem::permissions(scratch.root / "claude", std::filesystem::perms::owner_all);
    }
    const ReplayServer concordia(Json::array({sample.at("reply")}));
    const Environment environment(
        isolated(scratch, {{"ANTHROPIC_API_KEY", "secret"},
                           {"CLAUDECODE", "1"},
                           {"CONCORDIA_URL", " " + concordia.base() + "/ "},
                           {"CONCORDIA_COST_ONESHOT_QUEUE", box + "/queue/cost.jsonl"}}));
    ClaudeCliLlmConfig config{.bin = box + "/claude"};
    const auto& settings = sample.at("config");
    if (settings.contains("model")) config.model = settings.at("model").get<std::string>();
    if (settings.contains("systemPrompt"))
        config.system_prompt = settings.at("systemPrompt").get<std::string>();
    if (settings.contains("binArgs"))
        config.bin_args = settings.at("binArgs").get<std::vector<std::string>>();
    if (settings.contains("timeoutMs")) config.timeout_ms = settings.at("timeoutMs").get<double>();
    Json usage = Json::array();
    config.on_usage = [&](const cache::LlmUsage& value) {
        usage.push_back({{"inputTokens", value.input_tokens},
                         {"outputTokens", value.output_tokens},
                         {"cacheReadTokens", value.cache_read_tokens},
                         {"cacheCreationTokens", value.cache_creation_tokens}});
    };
    const auto client = create_claude_cli_llm(config);
    LAPILLI_CHECK(client.has_value());
    auto actual = text_outcome((*client)(sample.at("prompt").get<std::string>()));
    if (actual.contains("error")) {
        auto message = actual.at("error").get<std::string>();
        replace_all(message, box, "<box>");
        actual["error"] = message;
    }
    check_same(actual, sample.at("expected"));
    check_same(usage, sample.at("usage"));
    for (const auto* name : {"argv", "stdin", "leaked"})
        if (sample.contains(name))
            LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(scratch.root / name, 65536),
                             sample.at(name).get<std::string>());
    auto costs = concordia.requests();
    for (auto& cost : costs) cost["body"] = scrub(cost.at("body").get<std::string>(), box);
    check_same(costs, sample.at("costs"));
    const auto queued = lapilli::fs::read_file(scratch.root / "queue/cost.jsonl", 65536);
    LAPILLI_CHECK_EQ(queued.status == lapilli::fs::ReadStatus::ok, !sample.at("queued").is_null());
    if (!sample.at("queued").is_null()) check_same(scrub(queued.bytes, box), sample.at("queued"));
}

constexpr auto kClaudeCli = "The claude CLI adapter launches, parses, reports and fails like Node";
LAPILLI_TEST(kClaudeCli) {
    LAPILLI_CHECK_EQ(oracle().at("cli").size(), 17U);
    for (const auto& sample : oracle().at("cli")) check_cli(sample);
}
#endif
} // namespace
} // namespace anatomia::providers::test
