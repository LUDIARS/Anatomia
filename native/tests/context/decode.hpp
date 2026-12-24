// Domain: static-anatomy
#pragma once

#include "common/types.hpp"

#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace anatomia::tests::context::detail {

// Internal conversions share the JSON library's exception boundary in parse_context().
inline void require(bool valid) {
    if (!valid) throw std::invalid_argument{"invalid context field"};
}

// Require a JSON string, including any embedded NUL bytes.
inline std::string text(const Json& value) { return value.get<std::string>(); }
// Read a boolean without substituting a default.
inline bool boolean(const Json& value) { return value.get<bool>(); }

// Reject negative, fractional and out-of-range positions before conversion.
inline std::size_t index(const Json& value) {
    require(value.is_number_unsigned());
    const auto number = value.get<Json::number_unsigned_t>();
    require(std::in_range<std::size_t>(number));
    return static_cast<std::size_t>(number);
}

// Use the same floating point representation as JS Number.
inline double number(const Json& value) {
    require(value.is_number());
    return value.get<double>();
}

// Keep the serialized identity verbatim, including path-valued link sources.
inline AnchorId anchor(const Json& value) { return AnchorId{text(value)}; }

template <class T>
T choice(const Json& value, std::initializer_list<std::pair<std::string_view, T>> options) {
    const auto& name = value.get_ref<const std::string&>();
    for (const auto& [key, result] : options) {
        if (name == key) return result;
    }
    throw std::invalid_argument{"unknown context enum"};
}

template <std::invocable<const Json&> Decoder>
auto array_of(Decoder decode) {
    return [decode](const Json& value) {
        require(value.is_array());
        std::vector<std::invoke_result_t<Decoder, const Json&>> result;
        result.reserve(value.size());
        for (const auto& element : value) result.push_back(decode(element));
        return result;
    };
}

template <std::invocable<const Json&> Decoder>
auto nullable(Decoder decode) {
    return [decode](const Json& value) {
        std::optional<std::invoke_result_t<Decoder, const Json&>> result;
        if (!value.is_null()) result.emplace(decode(value));
        return result;
    };
}

template <std::invocable<const Json&> Decoder>
auto optional(const Json& object, std::string_view name, Decoder decode) {
    require(object.is_object());
    std::optional<std::invoke_result_t<Decoder, const Json&>> result;
    const auto it = object.find(name);
    if (it != object.end()) result.emplace(decode(*it));
    return result;
}

template <std::invocable<const Json&> Decoder>
auto optional_nullable(const Json& object, std::string_view name, Decoder decode) {
    require(object.is_object());
    OptionalNullable<std::invoke_result_t<Decoder, const Json&>> result;
    if (auto it = object.find(name); it != object.end()) {
        if (it->is_null()) {
            result = nullptr;
        } else {
            result = decode(*it);
        }
    }
    return result;
}

// JS Record fields are objects. Map fields are arrays of pairs, even when empty.
template <std::invocable<const Json&> Decoder>
auto record_of(Decoder decode) {
    return [decode](const Json& value) {
        require(value.is_object());
        lapilli::OrderedMap<std::string, std::invoke_result_t<Decoder, const Json&>> result;
        for (const auto& [key, entry] : value.items()) result.set(key, decode(entry));
        return result;
    };
}

template <std::invocable<const Json&> Key, std::invocable<const Json&> Value>
auto map_of(Key key, Value decode) {
    return [key, decode](const Json& value) {
        require(value.is_array());
        lapilli::OrderedMap<std::invoke_result_t<Key, const Json&>,
                            std::invoke_result_t<Value, const Json&>>
            result;
        for (const auto& pair : value) {
            require(pair.is_array() && pair.size() == 2);
            const auto id = key(pair.at(0));
            require(!result.has(id));
            result.set(id, decode(pair.at(1)));
        }
        return result;
    };
}

// Line and column are already expressed in Node coordinates.
inline SourcePosition position(const Json& value) {
    return {.line = index(value.at("line")), .column = index(value.at("column"))};
}

// Preserve both endpoints and the original path prefix.
inline SourceRange range(const Json& value) {
    return {.start = position(value.at("start")),
            .end = position(value.at("end")),
            .file_path = text(value.at("filePath"))};
}

// Decode lexical references separately from resolved graph edges.
inline ReferenceKind reference_kind(const Json& value) {
    using enum ReferenceKind;
    return choice<ReferenceKind>(
        value,
        {{"call", Call}, {"constructor", Constructor}, {"callback-reference", CallbackReference}});
}

// Map every TypeScript edge discriminant to its typed counterpart.
inline EdgeKind edge_kind(const Json& value) {
    using enum EdgeKind;
    return choice<EdgeKind>(value, {{"calls", Calls},
                                    {"depends", Depends},
                                    {"reads", Reads},
                                    {"writes", Writes},
                                    {"implements", Implements},
                                    {"overrides", Overrides},
                                    {"includes", Includes}});
}

// Map the code node category used by the graph and rule filters.
inline NodeKind node_kind(const Json& value) {
    using enum NodeKind;
    return choice<NodeKind>(value, {{"function", Function},
                                    {"method", Method},
                                    {"class", Class},
                                    {"module", Module},
                                    {"file", File}});
}

} // namespace anatomia::tests::context::detail
