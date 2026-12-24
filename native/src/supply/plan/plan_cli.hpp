// Domain: supply-verify
#pragma once

#include "cli/registry.hpp"
#include "supply/plan/collect.hpp"
#include "supply/plan/hints.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::cli {

struct CliArgs;

// Optional map guidance and any advisory diagnostic for the CLI.
struct ResolvedMapHints {
    std::optional<supply::PlanMapHints> hints;
    std::optional<std::string> note;
};

// Adapter declarations for src/adapters/plan-cli.ts. Map diagnostics are plan notes.
[[nodiscard]] Expected<std::vector<supply::PlanRepo>, Error> resolve_plan_repos(
    const CliArgs& args,
    std::span<const std::string> hinted_projects = std::span<const std::string>{});
// Convert map lookup issues into notes for the plan output.
[[nodiscard]] ResolvedMapHints resolve_map_hints(const CliArgs& args);
// Produce the CLI result for a parsed planning request.
[[nodiscard]] Result run_plan(const CliArgs& args);

} // namespace anatomia::cli
