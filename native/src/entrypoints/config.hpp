// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "entrypoints/types.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace anatomia::entrypoints {

// The effective entry configuration together with any load diagnostics.
struct LoadedEntryPointConfig {
    EntryPointConfig config;
    std::vector<EntryPointDiagnostic> diagnostics;
};

// Use the default traversal and exclude tests from convention detection.
[[nodiscard]] EntryPointConfig default_entry_point_config();
// Classify repository-relative paths with the entry detector's test rules.
[[nodiscard]] bool is_test_path(std::string_view rel_path);
// Validate the supplied JSON fields and fill omitted configuration values.
[[nodiscard]] Expected<EntryPointConfig, EntryPointFailure> normalize_entry_point_config(
    const Json& raw) noexcept;
// Identify the repository's configuration state for context caching.
[[nodiscard]] Expected<std::string, EntryPointFailure> compute_entry_point_config_revision(
    std::string_view repo_path) noexcept;
// Missing configuration selects defaults. Invalid files carry config-invalid in diagnostics.
[[nodiscard]] Expected<LoadedEntryPointConfig, EntryPointFailure> load_entry_point_config(
    std::string_view repo_path) noexcept;
// Check the supplied symbol against the configured name and path conditions.
[[nodiscard]] Expected<bool, EntryPointFailure> rule_matches(const EntryPointRule& rule,
                                                             const EntryPointSymbol& symbol);

} // namespace anatomia::entrypoints
