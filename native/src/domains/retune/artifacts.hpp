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
[[nodiscard]] std::filesystem::path child(const std::filesystem::path& parent,
                                          std::string_view name);
[[nodiscard]] std::vector<std::string> entries(const std::filesystem::path& path);
[[nodiscard]] std::optional<std::string> read(const std::filesystem::path& file);
[[nodiscard]] std::size_t count_field(const Json& object, std::string_view key);
void write_json(const std::filesystem::path& file, const Json& value);
[[nodiscard]] Json encode_taxonomy(const Taxonomy& taxonomy);
[[nodiscard]] Expected<std::optional<Taxonomy>, RetuneDiagnostic> read_taxonomy(
    std::string_view repo, std::optional<std::string_view> preferred) noexcept;

} // namespace anatomia::domains::retune::detail
