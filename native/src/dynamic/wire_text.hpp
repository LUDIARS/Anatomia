#pragma once

#include "dynamic/types.hpp"

namespace anatomia::dynamic::detail {
// JSON.parse permits escaped, unpaired UTF-16 units and numbers outside double range.
[[nodiscard]] std::optional<Json> read_wire(std::string_view utf8,
                                            const lapilli::json::JsonLimits& limits);
// Keep lone JS code units escaped on the UTF-8 wire, including in member names.
[[nodiscard]] std::string wire_bytes(const Json& value);
} // namespace anatomia::dynamic::detail
