#pragma once

#include <lapilli/json.hpp>

#include <cstdint>
#include <span>
#include <string_view>

// The input schemas of the MCP server. One table describes the arguments to the client and
// validates them, with the issue list that the Node server (zod) sends back.
namespace anatomia::mcp {

enum class Kind : std::uint8_t {
    String,
    Boolean,
    Number,
    PositiveInteger,
    NaturalNumber,
    Choice,
    Strings,
    Object,
    Objects,
    AnyObject,
    Record,
    // An object schema joined with a record schema. Both report a value of another type.
    ObjectRecord,
    // A record of AnyObject.
    ObjectMap,
};

// Rows are constant data. The spans and the text refer to static storage.
struct Field {
    std::string_view name;
    Kind kind = Kind::String;
    bool required = false;
    std::string_view description{};
    std::span<const std::string_view> choices{};
    std::span<const Field> fields{};
};

struct ToolSchema {
    std::string_view name;
    std::string_view description;
    std::span<const Field> arguments;
};

// In registration order, one for each entry of tools().
[[nodiscard]] std::span<const ToolSchema> tool_schemas();
[[nodiscard]] const ToolSchema* find_schema(std::string_view tool);
// The "inputSchema" member of tools/list.
[[nodiscard]] lapilli::Json input_schema(const ToolSchema& tool);

// The issues of an object with these fields, in field order and empty for a valid value.
// null stands for an absent value and path is the location of the object itself.
[[nodiscard]] lapilli::Json validate(const lapilli::Json* value, std::span<const Field> fields,
                                     const lapilli::Json& path = lapilli::Json::array());

} // namespace anatomia::mcp
