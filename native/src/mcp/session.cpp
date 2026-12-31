#include "mcp/session.hpp"

#include "mcp/schema.hpp"
#include "obs/request_usage.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <istream>
#include <ostream>
#include <utility>

namespace anatomia::mcp {
namespace {
using lapilli::Json;
constexpr int kMethodNotFound = -32601;
constexpr int kInternalError = -32603;
constexpr std::string_view kRelatedTask = "io.modelcontextprotocol/related-task";
// A diff arrives as one string. V8 caps a string at this many UTF-16 units.
constexpr lapilli::json::JsonLimits kLimits{.max_bytes = 0x1fffffe8};

// The first is the newest, which answers a client that asks for an unknown version.
constexpr std::array<std::string_view, 5> kVersions{"2025-11-25", "2025-06-18", "2025-03-26",
                                                    "2024-11-05", "2024-10-07"};

constexpr std::array kTask{Field{"ttl", Kind::Number}};
constexpr std::array kTaskParams{Field{"task", Kind::Object, false, {}, {}, kTask}};
constexpr std::array kCallParams{kTaskParams[0], Field{"name", Kind::String, true},
                                 Field{"arguments", Kind::Record}};
constexpr std::array kListParams{Field{"cursor"}};

constexpr std::array kSampling{Field{"context", Kind::AnyObject}, Field{"tools", Kind::AnyObject}};
constexpr std::array kForm{Field{"applyDefaults", Kind::Boolean}};
constexpr std::array kElicitation{Field{"form", Kind::ObjectRecord, false, {}, {}, kForm},
                                  Field{"url", Kind::AnyObject}};
constexpr std::array kRoots{Field{"listChanged", Kind::Boolean}};
constexpr std::array kTaskSampling{Field{"createMessage", Kind::AnyObject}};
constexpr std::array kTaskElicitation{Field{"create", Kind::AnyObject}};
constexpr std::array kTaskRequests{
    Field{"sampling", Kind::Object, false, {}, {}, kTaskSampling},
    Field{"elicitation", Kind::Object, false, {}, {}, kTaskElicitation}};
constexpr std::array kTasks{Field{"list", Kind::AnyObject}, Field{"cancel", Kind::AnyObject},
                            Field{"requests", Kind::Object, false, {}, {}, kTaskRequests}};
constexpr std::array kCapabilities{
    Field{"experimental", Kind::ObjectMap},
    Field{"sampling", Kind::Object, false, {}, {}, kSampling},
    Field{"elicitation", Kind::ObjectRecord, false, {}, {}, kElicitation},
    Field{"roots", Kind::Object, false, {}, {}, kRoots},
    Field{"tasks", Kind::Object, false, {}, {}, kTasks},
    Field{"extensions", Kind::ObjectMap}};
constexpr std::array<std::string_view, 2> kThemes{"light", "dark"};
constexpr std::array kIcon{Field{"src", Kind::String, true}, Field{"mimeType"},
                           Field{"sizes", Kind::Strings},
                           Field{"theme", Kind::Choice, false, {}, kThemes}};
constexpr std::array kClient{Field{"name", Kind::String, true},
                             Field{"title"},
                             Field{"icons", Kind::Objects, false, {}, {}, kIcon},
                             Field{"version", Kind::String, true},
                             Field{"websiteUrl"},
                             Field{"description"}};
constexpr std::array kInitialize{Field{"protocolVersion", Kind::String, true},
                                 Field{"capabilities", Kind::Object, true, {}, {}, kCapabilities},
                                 Field{"clientInfo", Kind::Object, true, {}, {}, kClient}};

const Json* member(const Json& object, std::string_view key) {
    const auto found = object.find(key);
    return found == object.end() ? nullptr : &*found;
}

bool is_token(const Json& value) {
    return value.is_string() || (value.is_number() && lapilli::js_math::js_is_safe_integer(
                                                          lapilli::json::js_number_value(value)));
}

// "params" may hold anything but its metadata has a fixed form.
bool valid_params(const Json& params) {
    if (!params.is_object()) return false;
    const auto* meta = member(params, "_meta");
    if (meta == nullptr) return true;
    if (!meta->is_object()) return false;
    if (const auto* token = member(*meta, "progressToken"); token && !is_token(*token))
        return false;
    const auto* task = member(*meta, kRelatedTask);
    if (task == nullptr) return true;
    if (!task->is_object()) return false;
    const auto* id = member(*task, "taskId");
    return id != nullptr && id->is_string();
}

// A request has an id, a method and no unknown member. All other messages need no answer.
bool is_request(const Json& message) {
    if (!message.is_object()) return false;
    const auto* version = member(message, "jsonrpc");
    const auto* id = member(message, "id");
    const auto* method = member(message, "method");
    if (!version || *version != "2.0" || !id || !is_token(*id) || !method || !method->is_string())
        return false;
    const auto* params = member(message, "params");
    return message.size() == (params ? 4U : 3U) && (!params || valid_params(*params));
}

std::string failure(const Json& id, int code, std::string message) {
    return lapilli::json::stringify({{"jsonrpc", "2.0"},
                                     {"id", id},
                                     {"error", {{"code", code}, {"message", std::move(message)}}}});
}

std::string success(const Json& id, Json result) {
    return lapilli::json::stringify(
        {{"result", std::move(result)}, {"jsonrpc", "2.0"}, {"id", id}});
}

// Requests for an asynchronous task need a store that this server does not have.
bool wants_task(const Json* params) {
    return params != nullptr && params->contains("task") && validate(params, kTaskParams).empty();
}

Json content(std::string text) {
    return {{"content", Json::array({{{"type", "text"}, {"text", std::move(text)}}})}};
}

Json tool_error(std::string message) {
    auto result = content(std::move(message));
    result["isError"] = true;
    return result;
}

Json initialize(const Json& params) {
    const auto& wanted = params.at("protocolVersion").get_ref<const std::string&>();
    const auto known = std::ranges::find(kVersions, wanted);
    return {{"protocolVersion", known == kVersions.end() ? kVersions.front() : *known},
            {"capabilities", {{"tools", {{"listChanged", true}}}}},
            {"serverInfo", {{"name", "anatomia"}, {"version", "0.1.0"}}}};
}

// Project tools are listed only when a registry backs the server.
bool offered(const ToolContext& context, const ToolView& tool) {
    return context.manager != nullptr || !tool.requires_manager;
}

Json list_tools(const ToolContext& context) {
    auto list = Json::array();
    for (const auto& tool : tools()) {
        const auto* schema = find_schema(tool.name);
        if (schema == nullptr || !offered(context, tool)) continue;
        list.push_back({{"name", schema->name},
                        {"description", schema->description},
                        {"inputSchema", input_schema(*schema)},
                        {"execution", {{"taskSupport", "forbidden"}}}});
    }
    return {{"tools", std::move(list)}};
}

Json call_tool(const ToolContext& context, const Json& params) {
    const auto& name = params.at("name").get_ref<const std::string&>();
    const auto* tool = find_tool(name);
    const auto* schema = find_schema(name);
    if (tool == nullptr || schema == nullptr || !offered(context, *tool))
        return tool_error("MCP error -32602: Tool " + name + " not found");
    const auto* args = member(params, "arguments");
    if (const auto issues = validate(args, schema->arguments); !issues.empty())
        return tool_error("MCP error -32602: Input validation error: Invalid arguments for tool " +
                          name + ": " + lapilli::json::stringify(issues, 2));
    try {
        const auto result = obs::observe_request(
            "mcp", name, [&] { return tool->invoke(context, *args); }, obs::caller_from_env(),
            [](const Result& r) { return r ? 200 : 500; });
        if (!result) return tool_error(result.error().message);
        return content(lapilli::json::stringify(*result));
    } catch (const std::exception& error) {
        return tool_error(error.what());
    }
}

struct Method {
    std::string_view name;
    std::span<const Field> params;
    bool needs_params;
    Json (*run)(const ToolContext&, const Json&);
};

constexpr std::array kMethods{
    Method{"ping", {}, false, [](const ToolContext&, const Json&) { return Json::object(); }},
    Method{"initialize", kInitialize, true,
           [](const ToolContext&, const Json& params) { return initialize(params); }},
    Method{"tools/list", kListParams, false,
           [](const ToolContext& context, const Json&) { return list_tools(context); }},
    Method{"tools/call", kCallParams, true, call_tool},
};
} // namespace

std::optional<std::string> Session::handle(std::string_view line) const {
    // JSON.parse rejects a byte order mark, which the native parser would skip.
    if (line.starts_with("\xEF\xBB\xBF")) return std::nullopt;
    const auto message = lapilli::json::try_parse(line, kLimits);
    if (!message || !is_request(*message)) return std::nullopt;
    const auto& id = message->at("id");
    const auto& name = message->at("method").get_ref<const std::string&>();
    const auto method = std::ranges::find(kMethods, name, &Method::name);
    if (method == kMethods.end()) return failure(id, kMethodNotFound, "Method not found");
    const auto* params = member(*message, "params");
    if (wants_task(params))
        return failure(id, kInternalError,
                       "Server does not support task creation (required for " + name + ")");
    if (params != nullptr || method->needs_params) {
        const auto issues = validate(params, method->params, Json::array({"params"}));
        if (!issues.empty())
            return failure(id, kInternalError, lapilli::json::stringify(issues, 2));
    }
    return success(id, method->run(context_, params ? *params : Json::object()));
}

void serve(const Session& session, std::istream& input, std::ostream& output) {
    std::string line;
    while (std::getline(input, line)) {
        if (input.eof()) return;
        if (line.ends_with('\r')) line.pop_back();
        const auto reply = session.handle(line);
        if (reply) output << *reply << '\n' << std::flush;
    }
}

} // namespace anatomia::mcp
