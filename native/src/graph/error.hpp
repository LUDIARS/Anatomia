#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string_view>

namespace anatomia::graph {

// Preserve the original text or digest failure across graph operations.
enum class GraphError : std::uint8_t {
    InvalidEncoding,
    ResourceLimit,
    CollationFailed,
    DigestFailed,
    MissingAnchor,
    MissingFileHash,
    InvalidHex,
};

// Stable diagnostic label for callers, independent of the failing input.
[[nodiscard]] constexpr std::string_view to_string(GraphError error) noexcept {
    switch (error) {
        case GraphError::InvalidEncoding: return "InvalidEncoding";
        case GraphError::ResourceLimit: return "ResourceLimit";
        case GraphError::CollationFailed: return "CollationFailed";
        case GraphError::DigestFailed: return "DigestFailed";
        case GraphError::MissingAnchor: return "MissingAnchor";
        case GraphError::MissingFileHash: return "MissingFileHash";
        case GraphError::InvalidHex: return "InvalidHex";
    }
    return "UnknownGraphError";
}
} // namespace anatomia::graph
