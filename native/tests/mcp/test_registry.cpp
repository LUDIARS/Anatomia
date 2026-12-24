// Domain: delivery-surface
#include "mcp/registry.hpp"

#include <lapilli/process.hpp>
#include <lapilli/test/check.hpp>

#include <algorithm>
#include <array>
#include <vector>

LAPILLI_TEST("registration order and ProjectManager boundary match Node") {
    constexpr std::array kNames{
        "anatomia.map.domains",
        "anatomia.map.functions",
        "anatomia.map.function",
        "anatomia.context",
        "anatomia.verify",
        "anatomia.where",
        "anatomia.find",
        "anatomia.callers",
        "anatomia.callees",
        "anatomia.impact",
        "anatomia.domains.suggest",
        "anatomia.scenes",
        "anatomia.knowledge.status",
        "anatomia.knowledge.migration.plan",
        "anatomia.projects.list",
        "anatomia.projects.add",
        "anatomia.projects.analyze",
    };
    const auto tools = anatomia::mcp::tools();
    LAPILLI_CHECK_EQ(tools.size(), kNames.size());
    std::vector<decltype(anatomia::mcp::ToolView::invoke)> handlers;
    for (std::size_t i = 0; i < tools.size(); ++i) {
        LAPILLI_CHECK_EQ(anatomia::mcp::find_tool(kNames[i]), &tools[i]);
        LAPILLI_CHECK_EQ(tools[i].requires_manager, i >= 11);
        LAPILLI_CHECK(tools[i].invoke != nullptr);
        LAPILLI_CHECK(std::ranges::find(handlers, tools[i].invoke) == handlers.end());
        handlers.push_back(tools[i].invoke);
    }
    LAPILLI_CHECK(anatomia::mcp::find_tool("anatomia.projects") == nullptr);
}

LAPILLI_TEST("version prints only the requested value") {
    lapilli::process::Spec spec;
    spec.argv = {"./anatomia-mcp", "--version"};
    const auto result = lapilli::process::run(spec);
    LAPILLI_CHECK(result.ok());
    LAPILLI_CHECK_EQ(result.out, "0.1.0\n");
    LAPILLI_CHECK(result.err.empty());
}
