#pragma once

#include "common/types.hpp"
#include "supply/landing.hpp"

#include <span>

// Records of this layer as JSON.stringify writes them. The shared records, such as a verdict or
// a context bundle, are in common/json_records.hpp.
namespace anatomia::supply {

[[nodiscard]] Json encode(const Landing& landing);
// { "landings": [...] }, the answer of every `where` entry point.
[[nodiscard]] Json encode_landings(std::span<const Landing> landings);

} // namespace anatomia::supply
