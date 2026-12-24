// Domain: delivery-surface
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>

namespace anatomia::branch {

enum class BranchError : std::uint8_t { Process, Input, Parse, Analysis };
// Name the error category independently of the input-specific diagnostic.
[[nodiscard]] std::string to_string(BranchError error);

// Preserve the original diagnostic, including input-dependent text shown by the adapters.
struct BranchFailure {
    BranchError code;
    std::string message;
};

template <class T>
using BranchResult = Expected<T, BranchFailure>;

} // namespace anatomia::branch
