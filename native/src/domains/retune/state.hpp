// Domain: domain-modeling
#pragma once

#include "domains/retune/error.hpp"
#include "domains/retune/types.hpp"

#include <optional>
#include <string_view>
#include <variant>

namespace anatomia::domains::retune {

// Read RETUNE_HALT_AFTER at runtime, retaining JavaScript Number semantics.
[[nodiscard]] double halt_after_iterations();
// Read the matching project history or start a fresh state.
[[nodiscard]] RetuneState load_state(std::string_view repo_path, std::string_view project);
// Persist the iteration history under the repository's .anatomia directory.
[[nodiscard]] Expected<std::monostate, RetuneDiagnostic> save_state(std::string_view repo_path,
                                                                    const RetuneState& state);
// Return a new state with the completed pass and its counts appended.
[[nodiscard]] RetuneState record_pass(const RetuneState& state, const Taxonomy& taxonomy,
                                      std::optional<std::string_view> at = std::nullopt);
// Check whether another automatic pass would exceed the current budget.
[[nodiscard]] bool should_halt_for_human(const RetuneState& state);

} // namespace anatomia::domains::retune
