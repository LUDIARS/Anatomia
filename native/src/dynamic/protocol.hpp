#pragma once

#include "dynamic/types.hpp"

namespace anatomia::dynamic {

// Own the UTF-8 wire bytes, without a line terminator. No view of event escapes.
[[nodiscard]] Expected<std::vector<std::byte>, TraceError> encode_event(
    const TraceEvent& event) noexcept;
// Decode one complete TextDecoder + JSON.parse input, including unknown event shapes.
[[nodiscard]] Expected<TraceEvent, TraceError> decode_event(
    std::span<const std::byte> bytes) noexcept;

} // namespace anatomia::dynamic
