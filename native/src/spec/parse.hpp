// Domain: spec-linkage
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "knowledge/base/okf_types.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::spec {

// Produce the ASCII slug used for display and URLs.
[[nodiscard]] std::string slugify(std::string_view text);

// Parse one file with an optional source label distinct from its physical path.
[[nodiscard]] Expected<std::vector<SpecClause>, knowledge::OkfDiagnostic> parse_md_file(
    std::string_view file_path, std::optional<std::string_view> source_file = std::nullopt,
    const knowledge::OkfParserOptions& options = knowledge::OkfParserOptions{}) noexcept;

// Parse in-memory Markdown using source_file as both path and label.
[[nodiscard]] Expected<std::vector<SpecClause>, knowledge::OkfDiagnostic> parse_md_text(
    std::string_view content, std::string_view source_file,
    const knowledge::OkfParserOptions& options = knowledge::OkfParserOptions{}) noexcept;

// Warn and skip individual invalid documents, retaining input order for the remaining clauses.
[[nodiscard]] Expected<std::vector<SpecClause>, knowledge::OkfDiagnostic> parse_spec_files(
    std::span<const std::string> paths,
    const knowledge::OkfParserOptions& options = knowledge::OkfParserOptions{}) noexcept;

} // namespace anatomia::spec
