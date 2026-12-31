#pragma once

#include "cli/registry.hpp"

#include <span>

namespace anatomia::cli::dev {

// The maintenance scripts of scripts/*.mjs as subcommands. They are not part of the published
// command table, so an unknown command is still reported without them.
[[nodiscard]] std::span<const CommandView> commands();

// scripts/measure.mjs [root...]: hash stability, coverage and one verified change.
[[nodiscard]] Result cmd_measure(Arguments);
// scripts/retune.mjs: one re-tune pass on RETUNE_REPO.
[[nodiscard]] Result cmd_retune(Arguments);
// scripts/self-analyze.mjs: the pipeline on ./src of the current directory.
[[nodiscard]] Result cmd_self_analyze(Arguments);

} // namespace anatomia::cli::dev
