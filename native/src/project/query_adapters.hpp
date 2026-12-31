#pragma once

#include "cli/registry.hpp"
#include "mcp/registry.hpp"
#include "project/query.hpp"

namespace anatomia::knowledge {
class KnowledgeApplicationService;
} // namespace anatomia::knowledge

namespace anatomia::cli::detail {
using project::detail::Lookup;

// Borrow argv and the request callback only until the command returns.
[[nodiscard]] Result run_symbol(Arguments args, Lookup operation, std::string_view command);
// Attribute each invocation to its command and optional project action.
[[nodiscard]] Result observed(std::string_view command, std::string_view action,
                              std::string_view repo, std::optional<std::string_view> project,
                              const std::function<Result()>& run);
// Project removal emits compact JSON. All other JSON responses use two spaces.
[[nodiscard]] Result formatted(const Json& value, int code = 0, int indent = 2);
} // namespace anatomia::cli::detail

namespace anatomia::mcp::detail {
using project::detail::Lookup;
inline constexpr std::string_view kManagerRequired =
    "Project tools require a ProjectManager-backed server (single-project mode has no registry).";

// Handler inputs have already been decoded by the transport. Borrow string arguments for one call.
[[nodiscard]] Result symbols(const ToolContext& source, const Json& args, Lookup operation);
// Read a required string argument without coercion.
[[nodiscard]] Expected<std::string_view, Error> text(const Json& args, std::string_view key);
// The context and its graph stay alive for the duration of the callback.
[[nodiscard]] Result with_analysis(const ToolContext& source, const Json& args,
                                   const std::function<Result(const core::AnalysisContext&)>& run);
// Omission requests the selected project. An explicit empty id stays empty.
[[nodiscard]] Expected<std::optional<std::string_view>, Error> project_id(const Json& args);
// Open the knowledge service of the requested project. It needs the registry.
[[nodiscard]] Result with_knowledge(
    const ToolContext& source, const Json& args,
    const std::function<Result(knowledge::KnowledgeApplicationService&)>& run);
} // namespace anatomia::mcp::detail
