#include "mcp/schema.hpp"

#include <lapilli/js_math.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace anatomia::mcp {
namespace {
using lapilli::Json;
constexpr std::string_view kProject = "Project id (defaults to selected)";
constexpr std::string_view kHits = "Maximum hits to return";
constexpr double kMaxSafe = 9007199254740991.0;

constexpr std::array<std::string_view, 2> kLayers{"business", "program"};
constexpr std::array<std::string_view, 3> kModes{"exact", "prefix", "substring"};
constexpr std::array kPlainProject{Field{"project"}};
constexpr std::array kProjectOnly{Field{"project", Kind::String, false, kProject}};
constexpr std::array kMapFunctions{Field{"domainId", Kind::String, true},
                                   Field{"project"},
                                   Field{"limit", Kind::PositiveInteger},
                                   Field{"offset", Kind::NaturalNumber},
                                   Field{"layer", Kind::Choice, false, {}, kLayers},
                                   Field{"name"}};
constexpr std::array kMapFunction{Field{"anchor", Kind::String, true}, Field{"project"}};
constexpr std::array kContext{Field{"task", Kind::String, true, "Free-text task description"},
                              kProjectOnly[0]};
constexpr std::array kVerify{Field{"diff", Kind::String, true, "C++/C#/TS source diff to verify"},
                             kProjectOnly[0]};
constexpr std::array kWhere{
    Field{"task", Kind::String, true, "Task description to find landing for"}, kProjectOnly[0]};
constexpr std::array kFind{Field{"name", Kind::String, true, "Function name to find"},
                           kProjectOnly[0],
                           Field{"mode", Kind::Choice, false,
                                 "Match mode; exact falls back to substring on zero hits", kModes},
                           Field{"limit", Kind::PositiveInteger, false, kHits}};
constexpr std::array kNeighbours{
    Field{"symbol", Kind::String, true, "Function name or 16-hex anchor id"}, kProjectOnly[0],
    Field{"limit", Kind::PositiveInteger, false, kHits}};
constexpr std::array kImpact{Field{"anchor", Kind::String, true, "AnchorId to start BFS from"},
                             kProjectOnly[0]};
constexpr std::array kSuggest{
    kProjectOnly[0],
    Field{"noLlm", Kind::Boolean, false, "Use deterministic spec-heading seeds instead of the LLM"},
    Field{"only", Kind::Strings, false, "Optional domain-name allowlist"}};
constexpr std::array kAddProject{
    Field{"name", Kind::String, true, "Human-readable project name"},
    Field{"rootPath", Kind::String, true, "Absolute path to the project root"}};

constexpr std::array kTools{
    ToolSchema{"anatomia.map.domains",
               "Read the prepared business and program domain catalog for a focused feature "
               "investigation. Global investigation and refactoring should use broader tools.",
               kPlainProject},
    ToolSchema{"anatomia.map.functions",
               "Read one prepared domain function shard for a focused feature investigation "
               "without analysis. Use global tools for refactoring or broad research.",
               kMapFunctions},
    ToolSchema{"anatomia.map.function", "Find prepared domains of a function anchor.",
               kMapFunction},
    ToolSchema{"anatomia.context", "Assemble a deterministic ContextBundle for an AI coding task.",
               kContext},
    ToolSchema{"anatomia.verify", "Run the 5-gate architectural verify pipeline on a code diff.",
               kVerify},
    ToolSchema{"anatomia.where", "Resolve the landing point(s) for a coding task.", kWhere},
    ToolSchema{"anatomia.find",
               "Find function symbols and call fan counts without reading source files.", kFind},
    ToolSchema{"anatomia.callers",
               "List callers of a function symbol or anchor without reading source files.",
               kNeighbours},
    ToolSchema{"anatomia.callees",
               "List callees of a function symbol or anchor without reading source files.",
               kNeighbours},
    ToolSchema{"anatomia.impact",
               "Return BFS-reachable anchors from a given code anchor (impact radius).", kImpact},
    ToolSchema{"anatomia.domains.suggest",
               "Suggest coarse domains by analyzing the project's spec with an LLM.", kSuggest},
    ToolSchema{"anatomia.scenes",
               "Read the revision-validated canonical scene manifest without mutating the "
               "repository.",
               kProjectOnly},
    ToolSchema{"anatomia.knowledge.status",
               "Read canonical knowledge head, source revision, and projection rebuild status.",
               kProjectOnly},
    ToolSchema{"anatomia.knowledge.migration.plan",
               "Dry-run legacy knowledge migration; reports inventory, conflicts, diff operations, "
               "and retained originals.",
               kProjectOnly},
    ToolSchema{"anatomia.projects.list",
               "List registered projects and the currently selected project id.",
               {}},
    ToolSchema{"anatomia.projects.add", "Register a project by name and root path.", kAddProject},
    ToolSchema{"anatomia.projects.analyze",
               "Analyze a project (cache-aware) and report file/function counts.", kProjectOnly},
};

void describe_type(Json& schema, const Field& field) {
    switch (field.kind) {
        case Kind::Boolean: schema["type"] = "boolean"; break;
        case Kind::PositiveInteger:
        case Kind::NaturalNumber:
            schema["type"] = "integer";
            schema[field.kind == Kind::PositiveInteger ? "exclusiveMinimum" : "minimum"] = 0;
            schema["maximum"] = static_cast<std::int64_t>(kMaxSafe);
            break;
        case Kind::Choice:
            schema["type"] = "string";
            schema["enum"] = field.choices;
            break;
        case Kind::Strings:
            schema["type"] = "array";
            schema["items"] = {{"type", "string"}};
            break;
        default: schema["type"] = "string"; break;
    }
}

std::string_view type_name(const Json* value) {
    if (value == nullptr) return "undefined";
    if (value->is_null()) return "null";
    if (value->is_boolean()) return "boolean";
    if (value->is_number()) return "number";
    if (value->is_string()) return "string";
    return value->is_array() ? "array" : "object";
}

// Collects issues with the member order of zod's messages.
class Checker {
public:
    void object(const Json* value, std::span<const Field> fields, const Json& path) {
        if (value == nullptr || !value->is_object()) return mismatch("object", value, path);
        for (const auto& row : fields) {
            const auto found = value->find(row.name);
            const auto* item = found == value->end() ? nullptr : &*found;
            if (item != nullptr || row.required) field(item, row, below(path, row.name));
        }
    }

    [[nodiscard]] Json take() { return std::move(issues_); }

private:
    static Json below(Json path, const Json& key) {
        path.push_back(key);
        return path;
    }

    void mismatch(std::string_view expected, const Json* value, const Json& path) {
        issues_.push_back({{"expected", expected},
                           {"code", "invalid_type"},
                           {"path", path},
                           {"message", "Invalid input: expected " + std::string{expected} +
                                           ", received " + std::string{type_name(value)}}});
    }

    void out_of_range(bool big, double bound, const Json& path) {
        const auto limit = Json(static_cast<std::int64_t>(bound));
        issues_.push_back({{"code", big ? "too_big" : "too_small"},
                           {big ? "maximum" : "minimum", limit},
                           {"note", "Integers must be within the safe integer range."},
                           {"origin", "int"},
                           {"inclusive", true},
                           {"path", path},
                           {"message", (big ? "Too big: expected int to be <="
                                            : "Too small: expected int to be >=") +
                                           limit.dump()}});
    }

    void integer(const Json* value, bool positive, const Json& path) {
        if (value == nullptr || !value->is_number()) return mismatch("number", value, path);
        const auto number = lapilli::json::js_number_value(*value);
        if (std::trunc(number) != number) {
            issues_.push_back({{"expected", "int"},
                               {"format", "safeint"},
                               {"code", "invalid_type"},
                               {"path", path},
                               {"message", "Invalid input: expected int, received number"}});
            return;
        }
        if (number > kMaxSafe) out_of_range(true, kMaxSafe, path);
        if (number < -kMaxSafe) out_of_range(false, -kMaxSafe, path);
        if (positive ? number > 0 : number >= 0) return;
        issues_.push_back({{"origin", "number"},
                           {"code", "too_small"},
                           {"minimum", 0},
                           {"inclusive", !positive},
                           {"path", path},
                           {"message", std::string{"Too small: expected number to be "} +
                                           (positive ? ">0" : ">=0")}});
    }

    void choice(const Json* value, const Field& row, const Json& path) {
        if (value != nullptr && value->is_string() &&
            std::ranges::find(row.choices, value->get_ref<const std::string&>()) !=
                row.choices.end())
            return;
        std::string options;
        for (const auto option : row.choices)
            options.append(options.empty() ? "\"" : "|\"").append(option).append("\"");
        issues_.push_back({{"code", "invalid_value"},
                           {"values", row.choices},
                           {"path", path},
                           {"message", "Invalid option: expected one of " + options}});
    }

    void any_object(const Json* value, const Json& path) {
        // typeof [] is "object".
        if (value != nullptr && value->is_structured()) return;
        issues_.push_back({{"code", "custom"}, {"path", path}, {"message", "Invalid input"}});
    }

    void list(const Json* value, const Field& row, const Json& path) {
        if (value == nullptr || !value->is_array()) return mismatch("array", value, path);
        for (std::size_t i = 0; i < value->size(); ++i) {
            const auto& item = value->at(i);
            if (row.kind == Kind::Objects)
                object(&item, row.fields.as_span(), below(path, i));
            else if (!item.is_string())
                mismatch("string", &item, below(path, i));
        }
    }

    void field(const Json* value, const Field& row, const Json& path) {
        const bool plain = value != nullptr && value->is_object();
        switch (row.kind) {
            case Kind::String:
                if (value == nullptr || !value->is_string()) mismatch("string", value, path);
                break;
            case Kind::Boolean:
                if (value == nullptr || !value->is_boolean()) mismatch("boolean", value, path);
                break;
            case Kind::Number:
                if (value == nullptr || !value->is_number()) mismatch("number", value, path);
                break;
            case Kind::PositiveInteger: integer(value, true, path); break;
            case Kind::NaturalNumber: integer(value, false, path); break;
            case Kind::Choice: choice(value, row, path); break;
            case Kind::Strings:
            case Kind::Objects: list(value, row, path); break;
            case Kind::Object: object(value, row.fields.as_span(), path); break;
            case Kind::AnyObject: any_object(value, path); break;
            case Kind::Record:
                if (!plain) mismatch("record", value, path);
                break;
            case Kind::ObjectRecord:
                object(value, row.fields.as_span(), path);
                if (!plain) mismatch("record", value, path);
                break;
            case Kind::ObjectMap:
                if (!plain) return mismatch("record", value, path);
                for (const auto& [key, item] : value->items()) any_object(&item, below(path, key));
                break;
        }
    }

    Json issues_ = Json::array();
};
} // namespace

std::span<const ToolSchema> tool_schemas() { return kTools; }

const ToolSchema* find_schema(std::string_view tool) {
    const auto found = std::ranges::find(kTools, tool, &ToolSchema::name);
    return found == kTools.end() ? nullptr : &*found;
}

Json input_schema(const ToolSchema& tool) {
    auto properties = Json::object();
    auto required = Json::array();
    for (const auto& field : tool.arguments) {
        Json property = Json::object();
        // An optional wrapper copies the description before the type that it wraps.
        if (!field.required && !field.description.empty())
            property["description"] = field.description;
        describe_type(property, field);
        if (field.required && !field.description.empty())
            property["description"] = field.description;
        properties[std::string{field.name}] = std::move(property);
        if (field.required) required.push_back(field.name);
    }
    Json schema{{"$schema", "http://json-schema.org/draft-07/schema#"},
                {"type", "object"},
                {"properties", std::move(properties)}};
    if (!required.empty()) schema["required"] = std::move(required);
    return schema;
}

Json validate(const Json* value, std::span<const Field> fields, const Json& path) {
    Checker checker;
    checker.object(value, fields, path);
    return checker.take();
}

} // namespace anatomia::mcp
