#pragma once

#include "common/types.hpp"
#include "domains/retune/error.hpp"
#include "domains/retune/types.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains::retune::detail {

// Confine artifact paths to immediate children of the selected repository directory.
[[nodiscard]] std::filesystem::path directory(std::string_view repo, std::string_view relative);
// Validate the leaf before reading, removing or replacing any artifact.
[[nodiscard]] std::filesystem::path child(const std::filesystem::path& parent,
                                          std::string_view name);
// List immediate entries in the byte order used by Node readdir.
[[nodiscard]] std::vector<std::string> entries(const std::filesystem::path& path);
// Read optional UTF-8 text with a byte budget and replacement decoding.
[[nodiscard]] std::optional<std::string> read(const std::filesystem::path& file);
// Check JSON counters before converting them to a native count.
[[nodiscard]] std::size_t count_field(const Json& object, std::string_view key);
// Replace one file with two-space JSON and a trailing newline.
void write_json(const std::filesystem::path& file, const Json& value);
// Serialize the typed fields in pipeline insertion order.
[[nodiscard]] Json encode_taxonomy(const Taxonomy& taxonomy);
// Read the preferred or first taxonomy and preserve identity diagnostics.
[[nodiscard]] Expected<std::optional<Taxonomy>, RetuneDiagnostic> read_taxonomy(
    std::string_view repo, std::optional<std::string_view> preferred) noexcept;

} // namespace anatomia::domains::retune::detail
