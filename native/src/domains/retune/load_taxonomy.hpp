// Domain: domain-modeling
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::domains::retune {

using ModuleResolver =
    std::function<std::optional<std::string>(std::string_view rel_path, std::string_view name)>;

// The read-only view falls back to directory grouping on any missing or invalid taxonomy.
// The returned resolver owns its data independently of the loader.
[[nodiscard]] std::optional<ModuleResolver> load_taxonomy_resolver(
    std::string_view repo_path) noexcept;

} // namespace anatomia::domains::retune
