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

// Run one completion against prepared replies and report the answer with the requests.
struct Exchange {
    Json answer;
    Json requests;
    std::vector<double> input_tokens;
};

Exchange converse(Json replies, Json variables = Json::object()) {
    const obs::test::Scratch scratch;
    const ReplayServer server(std::move(replies));
    variables["ANTHROPIC_BASE_URL"] = " " + server.base() + "/ ";
    const Environment environment(isolated(scratch, std::move(variables)));
    Exchange exchange;
    const auto client =
        create_anthropic_llm({.api_key = "key",
                              .model = "claude-pinned",
                              .max_tokens = std::nullopt,
                              .on_usage = [&](const auto& usage) {
                                  exchange.input_tokens.push_back(usage.input_tokens);
                              }});
    LAPILLI_CHECK(client.has_value());
    exchange.answer = text_outcome((*client)("Domain: 会計"));
    exchange.requests = server.requests();
    return exchange;
}

Json reply(int status, std::string body, Json headers = Json::object()) {
    return {{"status", status}, {"body", std::move(body)}, {"headers", std::move(headers)}};
}

constexpr auto kMessages = "One Messages API call joins the text blocks and reports its usage";
LAPILLI_TEST(kMessages) {
    const auto exchange = converse(
        Json::array(
            {reply(200, R"({"content":[{"type":"text","text":"{\"a\":"},)"
                        R"({"type":"thinking","thinking":"no"},{"type":"text","text":"1}"}],)"
                        R"("usage":{"input_tokens":123,"cache_creation_input_tokens":null}})")}),
        {{"ANTHROPIC_AUTH_TOKEN", " token "}, {"ANTHROPIC_CUSTOM_HEADERS", "X-Extra: a:b \nnone"}});
    LAPILLI_CHECK_EQ(exchange.answer, Json({{"value", R"({"a":1})"}}));
    LAPILLI_CHECK_EQ(exchange.input_tokens, std::vector{123.0});
    LAPILLI_CHECK_EQ(exchange.requests.size(), 1U);
    const auto& request = exchange.requests.at(0);
    LAPILLI_CHECK_EQ(request.at("path"), "/v1/messages");
    LAPILLI_CHECK_EQ(request.at("x-api-key"), "key");
    LAPILLI_CHECK_EQ(request.at("authorization"), "Bearer token");
    LAPILLI_CHECK_EQ(request.at("anthropic-version"), "2023-06-01");
    LAPILLI_CHECK_EQ(request.at("x-extra"), "a:b");
    const auto body = lapilli::json::parse(request.at("body").get<std::string>());
    LAPILLI_CHECK_EQ(body.at("model"), "claude-pinned");
    LAPILLI_CHECK_EQ(body.at("max_tokens"), 1024);
    LAPILLI_CHECK_EQ(body.at("system").get<std::string>(), card_distiller_system_prompt);
    LAPILLI_CHECK_EQ(body.at("messages"),
                     Json::array({{{"role", "user"}, {"content", "Domain: 会計"}}}));
}

constexpr auto kRetries = "Overload and lock errors are tried three times, client errors once";
LAPILLI_TEST(kRetries) {
    const Json soon = {{"retry-after-ms", "1"}};
    const auto good = reply(200, R"({"content":[{"type":"text","text":"ok"}]})");
    const auto busy = reply(529, R"({"type":"error"})", soon);
    const auto recovered = converse(Json::array({busy, reply(409, "", soon), good}));
    LAPILLI_CHECK_EQ(recovered.answer, Json({{"value", "ok"}}));
    LAPILLI_CHECK_EQ(recovered.requests.size(), 3U);
    const auto exhausted = converse(Json::array({busy, busy, busy, good}));
    LAPILLI_CHECK_EQ(exhausted.answer, Json({{"error", R"(529 {"type":"error"})"}}));
    LAPILLI_CHECK_EQ(exhausted.requests.size(), 3U);
    LAPILLI_CHECK(exhausted.input_tokens.empty());

    const auto once = [&](const Json& only, const std::string& message) {
        const auto exchange = converse(Json::array({only, good}));
        LAPILLI_CHECK_EQ(exchange.answer, Json({{"error", message}}));
        LAPILLI_CHECK_EQ(exchange.requests.size(), 1U);
    };
    once(reply(400, R"({"error":{"message":"bad"}})"), R"(400 {"error":{"message":"bad"}})");
    once(reply(404, R"({"message":"gone"})"), "404 gone");
    once(reply(401, "plain"), "401 plain");
    once(reply(403, ""), "403 status code (no body)");
    once(reply(500, "null", {{"x-should-retry", "false"}}), "500 null");
}

constexpr auto kBadMessages = "An answer without content is an error, never an empty card";
LAPILLI_TEST(kBadMessages) {
    LAPILLI_CHECK_EQ(converse(Json::array({reply(200, "{}")})).answer,
                     Json({{"error", "Cannot read properties of undefined (reading 'filter')"}}));
    LAPILLI_CHECK(converse(Json::array({reply(200, "<html>")})).answer.contains("error"));
    const auto large = create_anthropic_llm(
        {.api_key = "key", .model = "claude-pinned", .max_tokens = 30000, .on_usage = {}});
    LAPILLI_CHECK(large.has_value());
    LAPILLI_CHECK((*large)("x").error().message.starts_with("Streaming is required"));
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
