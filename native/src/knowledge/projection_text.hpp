#pragma once
#include <string>
#include <string_view>

namespace anatomia::knowledge::detail {
// Normalize CRLF and lone carriage returns for OKF writes.
[[nodiscard]] std::string normalize_lines(std::string_view input);
// Both generated OKF trees use an ASCII suffix and the digest of the entire identity.
[[nodiscard]] std::string okf_file_name(std::string_view id, std::string_view fallback);
// Quote only after NFC normalization, leaving Markdown body text unchanged.
[[nodiscard]] std::string yaml_string(std::string_view value);
} // namespace anatomia::knowledge::detail
