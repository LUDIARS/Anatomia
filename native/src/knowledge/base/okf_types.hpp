// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "knowledge/types.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::knowledge {

// The caller can override the source label separately from the file used for routing.
struct OkfParserOptions {
    std::optional<std::string> source_file;
    std::optional<std::string> project_id;
    std::optional<std::string> generated_root;
    std::optional<std::string> domain_root;
    std::optional<std::string> annotation_root;
};

enum class OkfError : std::uint8_t {
    ReadFailed,
    InvalidType,
    DomainKindMismatch,
    AnnotationKindMismatch,
    IdentityFailed,
    DigestFailed,
    DecodeFailed,
};

// Render the error category without caller-supplied data.
[[nodiscard]] std::string_view to_string(OkfError error) noexcept;

// Keep the detailed Node diagnostic (including the offending type and file) for batch warnings.
struct OkfDiagnostic {
    OkfError code{};
    std::string message;
};

// The document is owned by the knowledge layer. These signatures do not expose a decoder.
using ParseOkfContent = Expected<ParsedOkfDocument, OkfDiagnostic>(
    std::string_view, std::string_view, const OkfParserOptions&) noexcept;
using ParseOkfFile = Expected<ParsedOkfDocument, OkfDiagnostic>(std::string_view,
                                                                const OkfParserOptions&) noexcept;

} // namespace anatomia::knowledge
