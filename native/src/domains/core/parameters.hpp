#pragma once

#include <lapilli/json.hpp>

#include <optional>
#include <string_view>

namespace anatomia::domains::parameters {
// Missing keys inherit the caller's default. A present key of the wrong type is an error.
template <class T>
    requires requires(const lapilli::Json& value) { value.get<T>(); }
std::optional<T> optional_value(const lapilli::Json& object, std::string_view key) {
    const auto field = object.find(key);
    if (field == object.end()) return {};
    return field->get<T>();
}
} // namespace anatomia::domains::parameters
