#pragma once

#include "common/expected.hpp"

#include <lapilli/json.hpp>

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace anatomia::augur {

// What one Augur process left behind. No exit code means it never exited by itself.
struct PlanResult {
    bool ok = false;
    std::string out;
    std::string err;
    std::optional<int> exit_code;
};

// Runs the CLI at a path with one request on its stdin.
using Runner = std::function<PlanResult(const std::string&, const lapilli::Json&)>;

// No Augur checkout was found: a setup problem.
struct Unavailable {
    std::string message;
    std::string augur_dir;
};

// Augur ran and refused, or answered something other than a plan.
struct PlanFailed {
    std::string message;
    std::string detail;
    std::optional<int> exit_code;
};

using PlanError = std::variant<Unavailable, PlanFailed>;

// Augur itself still runs on Node, which must be on PATH.
struct SpawnOptions {
    std::string node = "node";
    std::chrono::milliseconds timeout{std::chrono::minutes(10)};
};

// The checkout named by ANATOMIA_AUGUR_DIR, or ../Augur, as an absolute path.
[[nodiscard]] std::string resolve_augur_dir();
[[nodiscard]] Expected<std::string, Unavailable> resolve_augur_cli(std::string_view augur_dir);
// Start the CLI without a shell and wait for it.
[[nodiscard]] PlanResult spawn_augur(const std::string& cli_path, const lapilli::Json& request,
                                     const SpawnOptions& options = SpawnOptions{});
// Run one plan and return its JSON object. A given runner needs no checkout.
[[nodiscard]] Expected<lapilli::Json, PlanError> request_augur_plan(const lapilli::Json& request,
                                                                    const Runner& run = Runner{});

} // namespace anatomia::augur
