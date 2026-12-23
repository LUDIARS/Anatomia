#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::knowledge {

// knowledge/types.hpp owns the profile, route and parsed document.
struct ParsedOkfDocument;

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
    OkfError code;
    std::string message;
};

// Only authored spec documents emit clauses. Other routes still return document metadata.
[[nodiscard]] Expected<ParsedOkfDocument, OkfDiagnostic> parse_okf_content(
    std::string_view content, std::string_view file_path,
    const OkfParserOptions& options = {}) noexcept;

// Read UTF-8 and apply the same frontmatter, routing and revision rules as parse_okf_content.
[[nodiscard]] Expected<ParsedOkfDocument, OkfDiagnostic> parse_okf_file(
    std::string_view file_path, const OkfParserOptions& options = {}) noexcept;

} // namespace anatomia::knowledge
