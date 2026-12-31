#pragma once

#include "cli/registry.hpp"
#include "common/expected.hpp"
#include "graph/symbol_lookup.hpp"

#include <lapilli/json.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::cli {

// The flags that parseArgs() in src/adapters/cli.ts reads for every subcommand without a grammar
// of its own: verify, context, where, find, callers, callees, review, spec-review, domain-review,
// pr-review, export-graph, screens, scenes and entrypoints. A present but empty optional is the
// empty string that the user typed; most commands treat it like an absent one.
struct CommonArgs {
    std::string repo;
    std::optional<std::string> project;
    std::optional<std::string> diff;
    std::optional<std::string> file;
    std::optional<std::string> task;
    std::string symbol;
    std::optional<graph::SymbolLookupOptions::Mode> mode;
    std::optional<double> limit;
    bool json = false;
    std::optional<std::string> output;
    std::optional<std::string> baseline;
    std::optional<std::string> write_baseline;
    std::optional<std::string> base;
    bool enforce_dual_layer_domain_gate = false;
    std::optional<std::size_t> scene_max_depth;
    std::optional<std::string> entry_ref;
    bool unrooted = false;
    bool frontier = false;
    bool by_layer = false;
    bool export_entrypoints = false;
    // "--plan" without a value is the empty string: use the newest plan of the repository.
    std::optional<std::string> plan_path;
};

// Diagnostics carry the "anatomia: " prefix of main().
[[nodiscard]] Expected<CommonArgs, Error> parse_common(std::string_view subcommand, Arguments args);

// parseInt(text, 10): NaN without a leading number.
[[nodiscard]] double parse_int(std::string_view text);

// Resolve --project through the registry, otherwise analyze --repo. The context lives for the
// callback only. An analysis failure is the exception message that Node prints.
[[nodiscard]] Result with_context(const CommonArgs& args,
                                  const std::function<Result(const core::AnalysisContext&)>& run);

// Log, count and time one invocation, as main() does around runCli().
[[nodiscard]] Result observed(std::string_view command, std::string_view action,
                              std::string_view repo, std::optional<std::string_view> project,
                              const std::function<Result()>& run);

// JSON.stringify(value, null, 2) as the command output.
[[nodiscard]] Result json_output(const lapilli::Json& value, int exit_code = 0);

} // namespace anatomia::cli
