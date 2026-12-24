// Domain: supply-verify
#pragma once

#include <string_view>

namespace anatomia::supply {

// Recognize conventional accessors and operator overloads.
[[nodiscard]] bool is_accessor_name(std::string_view name);
// Select names suitable for data definitions and exemplar lookup.
[[nodiscard]] bool is_public_api_name(std::string_view name);

} // namespace anatomia::supply
