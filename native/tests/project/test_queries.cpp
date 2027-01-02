#include "common/environment.hpp"
#include "fs/test_tree.hpp"
#include "mcp/registry.hpp"
#include "project/manager.hpp"
#include "project/paths.hpp"

#include <lapilli/process.hpp>

#include <filesystem>
#include <set>

namespace {
using namespace anatomia;
using fs::test::TestTree;
namespace disk = lapilli::fs;

Json prepare(const TestTree& tree) {
    const auto tests = disk::from_utf8(__FILE__).parent_path().parent_path();
    const auto committed =
        lapilli::json::parse(disk::read_file_or_throw(tests / "golden/05/queries.json", 1U << 20));
    const auto host = read_environment_variable("ANATOMIA_QUERY_FIXTURE_ORACLE");
    const auto reference =
        host ? lapilli::json::parse(disk::read_file_or_throw(disk::from_utf8(*host), 1U << 20))
             : committed;
    LAPILLI_CHECK_EQ(reference.at("fixture"), committed.at("fixture"));
    for (const auto& [group, identity] :
         {std::pair{"cli", std::vector<const char*>{"argv", "code"}},
          {"mcp", {"scope", "method"}}}) {
        const auto& got = reference.at(group);
        const auto& expected = committed.at(group);
        LAPILLI_CHECK_EQ(got.size(), expected.size());
        for (std::size_t i = 0; i != expected.size(); ++i)
            for (const auto* key : identity)
                LAPILLI_CHECK_EQ(got.at(i).at(key), expected.at(i).at(key));
    }
    for (const auto& [name, bytes] : reference.at("fixture").items()) {
        LAPILLI_CHECK(!disk::from_utf8(name).is_absolute() && !name.contains(".."));
        tree.write("shop/" + name, bytes.get<std::string>());
    }
    return reference;
}

void replace(std::string& text, std::string_view from, std::string_view to) {
    std::size_t offset = 0;
    while ((offset = text.find(from, offset)) != std::string::npos) {
        text.replace(offset, from.size(), to);
        offset += to.size();
    }
}

// Preserve JSON whitespace and key order. Only paths under this tree and the ISO timestamp vary.
std::string stable(std::string text, const TestTree& tree) {
    const auto root = tree.root();
    const auto quoted = lapilli::json::stringify(root);
    replace(text, quoted.substr(1, quoted.size() - 2), "<tmp>");
    replace(text, root, "<tmp>");
    constexpr std::string_view kFormat = "dddd-dd-ddTdd:dd:dd.dddZ";
    std::size_t offset = 0;
    while ((offset = text.find("\"addedAt\":", offset)) != std::string::npos) {
        const auto start = text.find('"', offset + std::string_view{"\"addedAt\":"}.size());
        LAPILLI_CHECK(start != std::string::npos);
        const auto time = text.substr(start + 1, kFormat.size());
        LAPILLI_CHECK_EQ(time.size(), kFormat.size());
        for (std::size_t i = 0; i < time.size(); ++i) {
            if (kFormat[i] == 'd')
                LAPILLI_CHECK(time[i] >= '0' && time[i] <= '9');
            else
                LAPILLI_CHECK_EQ(time[i], kFormat[i]);
        }
        text.replace(start + 1, time.size(), "<time>");
        offset = start + 1;
    }
    return text;
}

constexpr auto kCommands = "CLI executes each Node project and symbol request in an isolated home";
LAPILLI_TEST(kCommands) {
    const TestTree tree;
    const auto reference = prepare(tree);
    const auto exe = disk::to_utf8(std::filesystem::current_path() / "anatomia");
    std::set<std::string> commands;
    std::string mismatches;
    const auto& rows = reference.at("cli");
    LAPILLI_CHECK_EQ(rows.size(), 32U);
    for (const auto& row : rows) {
        lapilli::process::Spec process;
        process.cwd = tree.file("shop");
        process.env = {{"HOME", tree.root()},
                       {"ANATOMIA_HOME", disk::to_utf8(tree.file("home"))},
                       {"ANATOMIA_VESTIGIUM", "0"},
                       {"GIT_CONFIG_NOSYSTEM", "1"}};
        process.argv = row.at("argv").get<std::vector<std::string>>();
        commands.insert(process.argv.at(0));
        process.argv.insert(process.argv.begin(), exe);
        const auto result = lapilli::process::run(process);
        const auto out = stable(result.out, tree);
        const auto err = stable(result.err, tree);
        if (result.exit_code != row.at("code").get<int>() ||
            err != row.at("stderr").get<std::string>() ||
            out != row.at("stdout").get<std::string>()) {
            mismatches += lapilli::json::stringify(row.at("argv")) + " exit " +
                          std::to_string(result.exit_code) + "\n" + err + out + "\n";
        }
    }
    LAPILLI_CHECK_EQ(commands.size(), 4U);
    LAPILLI_CHECK_EQ(mismatches, std::string{});
}

constexpr auto kTools =
    "Direct MCP tools preserve Node selection, anchors, hit order and cache state";
LAPILLI_TEST(kTools) {
    const TestTree tree;
    const auto reference = prepare(tree);
    auto analysis = core::analyze(disk::to_utf8(tree.file("shop")));
    LAPILLI_CHECK(analysis);
    auto manager = project::ProjectManager::load({disk::to_utf8(tree.file("managed")), {}});
    LAPILLI_CHECK(manager);
    const auto& rows = reference.at("mcp");
    LAPILLI_CHECK_EQ(rows.size(), 17U);
    std::set<std::string> methods;
    for (const auto& row : rows) {
        const auto method = row.at("method").get<std::string>();
        methods.insert(method);
        const auto* tool = mcp::find_tool(method);
        LAPILLI_CHECK(tool != nullptr);
        mcp::ToolContext source;
        if (row.at("scope") == "managed")
            source.manager = &*manager;
        else
            source.analysis = &*analysis;
        auto args = row.at("input");
        if (args.contains("rootPath")) {
            const auto recorded_root = read_environment_variable("ANATOMIA_QUERY_FIXTURE_ORACLE")
                                           ? project::path::normalize("<tmp>/shop")
                                           : "<tmp>/shop";
            LAPILLI_CHECK_EQ(args.at("rootPath"), recorded_root);
            args["rootPath"] = disk::to_utf8(tree.file("shop"));
        }
        const auto result = tool->invoke(source, args);
        if (row.contains("error")) {
            LAPILLI_CHECK(!result);
            LAPILLI_CHECK_EQ(result.error().message, row.at("error").get<std::string>());
        } else {
            LAPILLI_CHECK(result);
            LAPILLI_CHECK_EQ(stable(lapilli::json::stringify(*result), tree),
                             row.at("result").get<std::string>());
        }
    }
    LAPILLI_CHECK_EQ(methods.size(), 7U);
}
} // namespace
