// Domain: delivery-surface
#pragma once

#include "common/expected.hpp"

#include <span>
#include <string>
#include <string_view>

namespace anatomia::cli {

using Arguments = std::span<const std::string_view>;

// A completed command carries the text and exit status for the CLI.
struct Output {
    std::string output;
    int exit_code = 0;
};

// Handlers return diagnostics to the entry point for stderr reporting.
struct Error {
    std::string message;
    int exit_code = 1;
};

using Result = Expected<Output, Error>;
// The registry and the string literals backing each name live for the entire process.
struct CommandView {
    std::string_view name;
    Result (*invoke)(Arguments);
};

[[nodiscard]] std::span<const CommandView> commands();
[[nodiscard]] Result run(Arguments args);

[[nodiscard]] Result cmd_verify(Arguments);
[[nodiscard]] Result cmd_context(Arguments);
[[nodiscard]] Result cmd_where(Arguments);
[[nodiscard]] Result cmd_find(Arguments);
[[nodiscard]] Result cmd_callers(Arguments);
[[nodiscard]] Result cmd_callees(Arguments);
[[nodiscard]] Result cmd_review(Arguments);
[[nodiscard]] Result cmd_spec_review(Arguments);
[[nodiscard]] Result cmd_domain_review(Arguments);
[[nodiscard]] Result cmd_pr_review(Arguments);
[[nodiscard]] Result cmd_project(Arguments);
[[nodiscard]] Result cmd_export_graph(Arguments);
[[nodiscard]] Result cmd_web(Arguments);
[[nodiscard]] Result cmd_cache_stats(Arguments);
[[nodiscard]] Result cmd_integral(Arguments);
[[nodiscard]] Result cmd_domains(Arguments);
[[nodiscard]] Result cmd_trace(Arguments);
[[nodiscard]] Result cmd_screens(Arguments);
[[nodiscard]] Result cmd_scenes(Arguments);
[[nodiscard]] Result cmd_entrypoints(Arguments);
[[nodiscard]] Result cmd_knowledge(Arguments);
[[nodiscard]] Result cmd_links(Arguments);
[[nodiscard]] Result cmd_plan(Arguments);
[[nodiscard]] Result cmd_map(Arguments);
[[nodiscard]] Result cmd_code_check(Arguments);

} // namespace anatomia::cli
