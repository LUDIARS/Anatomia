// Domain: platform-foundation
#pragma once

#include "common/expected.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace anatomia::js {

// Keep malformed streams distinct from a valid entry exceeding the caller's limit.
enum class GzipError : std::uint8_t {
    InvalidData,
    OutputTooLarge,
    ResourceLimit,
    CompressionFailed,
};

// Stable diagnostic label with static storage.
[[nodiscard]] std::string_view to_string(GzipError error) noexcept;

// Binary strings match lapilli::fs. Embedded zero bytes count toward the size.
// Inputs are borrowed only during the call. Results own their bytes.
[[nodiscard]] Expected<std::string, GzipError> gzip(std::string_view bytes) noexcept;

// Apply the caller's byte limit during decompression, across all members of the stream.
[[nodiscard]] Expected<std::string, GzipError> gunzip(std::string_view compressed,
                                                      std::size_t max_output_length) noexcept;

} // namespace anatomia::js
