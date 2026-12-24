// Domain: platform-foundation
// API adapted from LUDIARS/Excubitor native/src/common/js_object.hpp at efcba3e.
#pragma once

#include <lapilli/json.hpp>

#include <string_view>

namespace anatomia::js {

// Canonical decimal keys in [0, 2^32 - 2]. Neither "01" nor "-0" is an array index.
[[nodiscard]] bool is_array_index(std::string_view key) noexcept;

// Reorder each object in the caller's JSON tree in place, including objects in arrays.
// Array indices sort numerically first. Other keys and array elements keep their order.
// The caller owns value throughout. References into reordered objects may be invalidated.
void order_keys(lapilli::Json& value);

} // namespace anatomia::js
