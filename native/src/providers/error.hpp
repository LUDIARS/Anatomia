// Domain: deterministic-cache
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>

namespace anatomia::providers {

enum class ProviderError : std::uint8_t {
    Configuration,
    Model,
    Transport,
    Response,
    Process,
    Embedding
};
// Name the error category independently of the input-specific diagnostic.
[[nodiscard]] std::string to_string(ProviderError error);

// Preserve the original diagnostic, including input-dependent text shown by the adapters.
struct ProviderFailure {
    ProviderError code;
    std::string message;
};

template <class T>
using ProviderResult = Expected<T, ProviderFailure>;

} // namespace anatomia::providers
