#include "dynamic/protocol.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>

// Exercise the wire decoder on every input. Successfully decoded values must serialize
// deterministically and survive a second pass through the bounded decoder.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) noexcept {
    const auto event = anatomia::dynamic::decode_event(std::as_bytes(std::span{data, size}));
    if (!event) return 0;
    const auto bytes = anatomia::dynamic::encode_event(*event);
    if (!bytes) std::abort();
    if (bytes->size() > lapilli::json::JsonLimits{}.max_bytes) return 0;
    const auto next = anatomia::dynamic::decode_event(*bytes);
    if (!next) std::abort();
    const auto again = anatomia::dynamic::encode_event(*next);
    if (!again || *again != *bytes) std::abort();
    return 0;
}
