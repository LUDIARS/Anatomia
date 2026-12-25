#pragma once
#include "knowledge/base/okf_types.hpp"

namespace anatomia::knowledge {
// Parse borrowed Markdown, retaining the source label independently of routing.
[[nodiscard]] Expected<ParsedOkfDocument, OkfDiagnostic> parse_okf_content(
    std::string_view content, std::string_view file_path,
    const OkfParserOptions& options = OkfParserOptions{}) noexcept;
// Read UTF-8 and use the same routing, identity and revision rules.
[[nodiscard]] Expected<ParsedOkfDocument, OkfDiagnostic> parse_okf_file(
    std::string_view file_path, const OkfParserOptions& options = OkfParserOptions{}) noexcept;
} // namespace anatomia::knowledge
