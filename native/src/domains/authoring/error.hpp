// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace anatomia::domains {

enum class AuthoringError : std::uint8_t {
    InvalidName,
    InvalidInput,
    DuplicateDefinition,
    Io,
    Digest,
    Model,
    Cache
};
// Return the stable diagnostic name for a domain editing failure.
[[nodiscard]] std::string_view to_string(AuthoringError error) noexcept;

// Preserve the detailed message alongside a machine-readable editing error.
struct AuthoringFailure {
    AuthoringError code;
    std::string message;
};

template <class T>
using AuthoringResult = Expected<T, AuthoringFailure>;

} // namespace anatomia::domains
