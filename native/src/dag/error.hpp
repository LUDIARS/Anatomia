// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace anatomia::dag {

// Keep the Node diagnostic (including the language, path or function name) for skipped files.
enum class DagError : std::uint8_t {
    InputTooLarge,
    ParserFailure,
    MissingBody,
    DigestFailed,
    MissingAnchor,
    MissingFileHash,
    InvalidHex,
    NoFunction,
};

// Preserve the failing path, function name or parser diagnostic for the caller.
struct DagDiagnostic {
    DagError code;
    std::string message;
};

// Return the stable category label independent of the input-specific message.
[[nodiscard]] std::string_view to_string(DagError code) noexcept;

} // namespace anatomia::dag
