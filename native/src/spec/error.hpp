// Domain: spec-linkage
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace anatomia::spec {

// Validation errors map to HTTP 400. Storage and provider failures stay distinct.
enum class SpecError : std::uint8_t {
    MissingEndpoints,
    UnknownClause,
    InvalidThreshold,
    MalformedLinks,
    MalformedStability,
    ReadFailed,
    WriteFailed,
    DigestFailed,
    EmbeddingFailed,
    CacheFailed,
    LinkFailed,
};

// Stable description of the category, independent of paths and user input.
[[nodiscard]] std::string_view to_string(SpecError error) noexcept;

// Preserve the precise message for the CLI and the web adapter.
struct SpecDiagnostic {
    SpecError code{};
    std::string message;
};

} // namespace anatomia::spec
