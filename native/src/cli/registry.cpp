#include "registry.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace anatomia::cli {
namespace {
constexpr std::array kCommands{
    Command{"verify", cmd_verify},
    Command{"context", cmd_context},
    Command{"where", cmd_where},
    Command{"find", cmd_find},
    Command{"callers", cmd_callers},
    Command{"callees", cmd_callees},
    Command{"review", cmd_review},
    Command{"spec-review", cmd_spec_review},
    Command{"domain-review", cmd_domain_review},
    Command{"pr-review", cmd_pr_review},
    Command{"project", cmd_project},
    Command{"export-graph", cmd_export_graph},
    Command{"web", cmd_web},
    Command{"cache-stats", cmd_cache_stats},
    Command{"integral", cmd_integral},
    Command{"domains", cmd_domains},
    Command{"trace", cmd_trace},
    Command{"screens", cmd_screens},
    Command{"scenes", cmd_scenes},
    Command{"entrypoints", cmd_entrypoints},
    Command{"knowledge", cmd_knowledge},
    Command{"links", cmd_links},
    Command{"plan", cmd_plan},
    Command{"map", cmd_map},
    Command{"code-check", cmd_code_check},
};
} // namespace

std::span<const Command> commands() { return kCommands; }

Result run(Arguments args) {
    const auto name = args.empty() ? std::string_view{} : args.front();
    const auto found = std::ranges::find(kCommands, name, &Command::name);
    if (found != kCommands.end()) return found->invoke(args.subspan(1));

    std::string message = "anatomia: Unknown subcommand \"";
    message.append(name).append("\". Expected: ");
    std::string_view separator;
    for (const auto& command : kCommands) {
        // Node main() dispatches code-check before parseArgs(), so it isn't in this message.
        if (command.name == "code-check") continue;
        message.append(separator).append(command.name);
        separator = " | ";
    }
    return Unexpected(Error{.message = std::move(message)});
}

} // namespace anatomia::cli
