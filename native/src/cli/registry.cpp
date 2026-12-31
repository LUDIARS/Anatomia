#include "registry.hpp"

#include "dev/dev.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace anatomia::cli {
namespace {
constexpr std::array kCommands{
    CommandView{"verify", cmd_verify},
    CommandView{"context", cmd_context},
    CommandView{"where", cmd_where},
    CommandView{"find", cmd_find},
    CommandView{"callers", cmd_callers},
    CommandView{"callees", cmd_callees},
    CommandView{"review", cmd_review},
    CommandView{"spec-review", cmd_spec_review},
    CommandView{"domain-review", cmd_domain_review},
    CommandView{"pr-review", cmd_pr_review},
    CommandView{"project", cmd_project},
    CommandView{"export-graph", cmd_export_graph},
    CommandView{"web", cmd_web},
    CommandView{"cache-stats", cmd_cache_stats},
    CommandView{"integral", cmd_integral},
    CommandView{"domains", cmd_domains},
    CommandView{"trace", cmd_trace},
    CommandView{"screens", cmd_screens},
    CommandView{"scenes", cmd_scenes},
    CommandView{"entrypoints", cmd_entrypoints},
    CommandView{"knowledge", cmd_knowledge},
    CommandView{"links", cmd_links},
    CommandView{"plan", cmd_plan},
    CommandView{"map", cmd_map},
    CommandView{"code-check", cmd_code_check},
};
} // namespace

std::span<const CommandView> commands() { return kCommands; }

Result run(Arguments args) {
    const auto name = args.empty() ? std::string_view{} : args.front();
    const auto found = std::ranges::find(kCommands, name, &CommandView::name);
    if (found != kCommands.end()) return found->invoke(args.subspan(1));
    const auto maintenance = dev::commands();
    const auto tool = std::ranges::find(maintenance, name, &CommandView::name);
    if (tool != maintenance.end()) return tool->invoke(args.subspan(1));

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
