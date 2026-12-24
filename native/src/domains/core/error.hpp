// Domain: domain-modeling
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace anatomia::domains {

enum class DomainError : std::uint8_t {
    ReservedName,
    InvalidDefinition,
    InvalidBuiltinSelection,
    InvalidPreset,
    InvalidRegex,
    InvalidTemplate,
    UnknownTemplate,
    PolicyOwnership,
    GraphQuery,
    ReadFailed,
    DigestFailed,
    CacheFailed,
    CompletionFailed,
};

// Stable category label for diagnostic consumers.
[[nodiscard]] std::string_view to_string(DomainError error) noexcept;

// Dynamic details carry paths, rule ids and the original diagnostic text.
struct DomainDiagnostic {
    DomainError code;
    std::string message;
};

} // namespace anatomia::domains
