// Domain: supply-verify
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>

namespace anatomia::review {

enum class ReviewError : std::uint8_t { Input, Graph, Analysis, Io, Digest, Diff, Verification };
// Name the error category independently of the input-specific diagnostic.
[[nodiscard]] std::string to_string(ReviewError error);

// Preserve the original diagnostic, including input-dependent text shown by the adapters.
struct ReviewFailure {
    ReviewError code;
    std::string message;
};

template <class T>
using ReviewResult = Expected<T, ReviewFailure>;

} // namespace anatomia::review
