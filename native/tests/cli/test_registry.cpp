// Domain: delivery-surface
#include "cli/registry.hpp"

#include <lapilli/process.hpp>
#include <lapilli/test/check.hpp>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace {
constexpr std::string_view kExpected =
    "verify | context | where | find | callers | callees | review | spec-review | domain-review | "
    "pr-review | project | export-graph | web | cache-stats | integral | domains | trace | screens "
    "| "
    "scenes | entrypoints | knowledge | links | plan | map";
} // namespace

LAPILLI_TEST("25 distinct entry points, including the separately parsed code-check") {
    const auto commands = anatomia::cli::commands();
    LAPILLI_CHECK_EQ(commands.size(), 25U);
    std::string names;
    std::vector<decltype(anatomia::cli::CommandView::invoke)> handlers;
    for (const auto& command : commands) {
        LAPILLI_CHECK(command.invoke != nullptr);
        LAPILLI_CHECK(std::ranges::find(handlers, command.invoke) == handlers.end());
        handlers.push_back(command.invoke);
        if (!names.empty()) names += " | ";
        names += command.name;
    }
    LAPILLI_CHECK_EQ(names, std::string{kExpected} + " | code-check");
}

LAPILLI_TEST("version is a single stdout line") {
    lapilli::process::Spec spec;
    spec.argv = {"./anatomia", "--version"};
    const auto result = lapilli::process::run(spec);
    LAPILLI_CHECK(result.ok());
    LAPILLI_CHECK_EQ(result.out, "0.1.0\n");
    LAPILLI_CHECK(result.err.empty());
}

LAPILLI_TEST("missing and unknown commands use the Node diagnostic on stderr") {
    for (const std::string name : {"", "unknown", "--help"}) {
        lapilli::process::Spec spec;
        spec.argv = {"./anatomia"};
        if (!name.empty()) spec.argv.push_back(name);
        const auto result = lapilli::process::run(spec);
        LAPILLI_CHECK_EQ(result.exit_code, 1);
        LAPILLI_CHECK(result.out.empty());
        LAPILLI_CHECK_EQ(result.err, "anatomia: Unknown subcommand \"" + name +
                                         "\". Expected: " + std::string{kExpected} + "\n");
    }
}
