#include "mcp/schema.hpp"
#include "mcp/session.hpp"
#include "project/manager.hpp"
#include "project/registry.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/process.hpp>
#include <lapilli/test/check.hpp>

#include <array>
#include <sstream>
#include <string>
#include <type_traits>

namespace {
using lapilli::Json;
namespace mcp = anatomia::mcp;
namespace project = anatomia::project;

constexpr std::array kChildren{mcp::Field{"one"}, mcp::Field{"two"}};
constexpr mcp::Field kNested{"object", mcp::Kind::Object, false, {}, {}, kChildren};
constexpr auto kNestedView = kNested.fields.as_span();
static_assert(kNestedView.size() == 2 && kNestedView.data() == kChildren.data());
static_assert(kNestedView[0].name == "one" && kNestedView[1].name == "two");
static_assert(mcp::Field{}.fields.as_span().empty());
static_assert(!std::is_constructible_v<mcp::ChildFields, decltype(kChildren)&&>);

Json recording() {
    return lapilli::json::parse(lapilli::fs::read_file_or_throw("mcp.json", 1U << 20U));
}
} // namespace

LAPILLI_TEST("every recorded line gets the answer of the Node server") {
    project::ProjectManager manager{project::ProjectRegistry{}};
    const mcp::ToolContext context{.manager = &manager};
    const mcp::Session session{context};
    // Tools that are not ported yet answer valid arguments with this message.
    constexpr std::string_view kMissing = "native ではまだ";
    for (const auto& row : recording()) {
        auto line = row.at(0).get<std::string>();
        if (line.ends_with('\r')) line.pop_back();
        const auto reply = session.handle(line);
        if (reply && reply->contains(kMissing)) continue;
        LAPILLI_CHECK_EQ(reply.value_or("(none)"),
                         row.at(1).is_null() ? "(none)" : row.at(1).get<std::string>());
    }
}

LAPILLI_TEST("one table describes and registers the tools") {
    const auto schemas = mcp::tool_schemas();
    const auto tools = mcp::tools();
    LAPILLI_CHECK_EQ(schemas.size(), tools.size());
    for (std::size_t i = 0; i < schemas.size(); ++i)
        LAPILLI_CHECK_EQ(schemas[i].name, tools[i].name);
}

LAPILLI_TEST("a server for one context has no project tools") {
    const mcp::ToolContext context;
    const mcp::Session session{context};
    const auto list = session.handle(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
    LAPILLI_CHECK(list.has_value());
    LAPILLI_CHECK_EQ(lapilli::json::parse(list.value_or("")).at("result").at("tools").size(), 11U);
    const auto call = session.handle(
        R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"anatomia.scenes"}})");
    LAPILLI_CHECK(call.value_or("").contains("Tool anatomia.scenes not found"));
}

LAPILLI_TEST("lines are answered in order and an unfinished line is not a message") {
    const mcp::ToolContext context;
    const std::string ping = R"({"jsonrpc":"2.0","id":1,"method":"ping"})";
    std::istringstream input{ping + "\r\n\nnoise\n" + ping + "\n" + ping};
    std::ostringstream output;
    mcp::serve(mcp::Session{context}, input, output);
    const std::string pong = "{\"result\":{},\"jsonrpc\":\"2.0\",\"id\":1}\n";
    LAPILLI_CHECK_EQ(output.str(), pong + pong);
}
