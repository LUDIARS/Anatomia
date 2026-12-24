// Domain: supply-verify
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>

namespace anatomia::supply {

enum class SupplyError : std::uint8_t {
    Input,
    Graph,
    Cache,
    Digest,
    Embedding,
    Plan,
    Io,
    Provider,
    Analysis
};
// Name the error category independently of the input-specific diagnostic.
[[nodiscard]] std::string to_string(SupplyError error);

// Preserve the original diagnostic, including input-dependent text shown by the adapters.
struct SupplyFailure {
    SupplyError code;
    std::string message;
};

template <class T>
using SupplyResult = Expected<T, SupplyFailure>;

} // namespace anatomia::supply
