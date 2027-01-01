// Replays screens, entrypoints, integral, trace and export-graph against the recorded Node runs.
#include "../fs/test_tree.hpp"
#include "common/js/regex.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/json.hpp>
#include <lapilli/process.hpp>
#include <lapilli/text.hpp>

#include <filesystem>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace {
namespace disk = std::filesystem;
using anatomia::fs::test::TestTree;
using Json = lapilli::json::Json;
using Files = std::map<std::string, std::string>;
constexpr std::string_view kPlace = "<CASE>";

std::string swap_all(std::string text, std::string_view from, std::string_view to) {
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
    return text;
}

// Same placeholders as the recorder: the directory and the measured time.
std::string masked(std::string text, const TestTree& tree) {
    text = swap_all(std::move(text), tree.root(), kPlace);
    for (const auto& [pattern, replacement] :
         {std::pair{"(elapsed )\\d+ms", "$1<TIME>ms"},
          std::pair{"(\"elapsedMs\": *)\\d+(?:\\.\\d+)?", "$1\"<TIME>\""}}) {
        auto regex = anatomia::js::Regex::compile(pattern, "g");
        LAPILLI_CHECK(regex.has_value());
        const auto out = regex->replace(text, replacement);
        LAPILLI_CHECK(out.has_value());
        text = lapilli::text::to_utf8(*out);
    }
    return text;
}

void write_all(const TestTree& tree, const std::string& directory, const Json& files) {
    for (const auto& [name, text] : files.items()) {
        tree.write(directory + name, swap_all(text.get<std::string>(), kPlace, tree.root()));
        if (name.ends_with(".sh"))
            disk::permissions(tree.file(directory + name), disk::perms::owner_exec,
                              disk::perm_options::add);
    }
}

Files snapshot(const TestTree& tree) {
    Files out;
    const auto repo = tree.file("market");
    for (const auto& entry : disk::recursive_directory_iterator(repo)) {
        if (!entry.is_regular_file()) continue;
        auto name = lapilli::fs::to_utf8(entry.path().lexically_relative(repo));
        // The logs hold times. The recorder leaves them out as well.
        if (name.starts_with("logs")) continue;
        out.emplace(swap_all(std::move(name), "\\", "/"),
                    lapilli::fs::read_file_or_throw(entry.path(), lapilli::unlimited));
    }
    return out;
}

Json changes(const Files& before, const TestTree& tree) {
    auto wrote = Json::object();
    for (const auto& [name, text] : snapshot(tree)) {
        const auto old = before.find(name);
        if (old == before.end() || old->second != text)
            wrote[name] = lapilli::crypto::sha256_hex(masked(text, tree));
    }
    return wrote;
}

lapilli::process::Result run(const TestTree& tree, const Json& argv, const Json& env) {
    lapilli::process::Spec spec;
    spec.argv = {lapilli::fs::to_utf8(disk::current_path() / "anatomia")};
    for (const auto& word : argv) spec.argv.push_back(word.get<std::string>());
    spec.cwd = tree.file("market");
    spec.env = {{"ANATOMIA_HOME", lapilli::fs::to_utf8(tree.file("home"))},
                {"ANATOMIA_VESTIGIUM", "0"}};
    for (const auto& [name, value] : env.items())
        spec.env.emplace_back(name, swap_all(value.get<std::string>(), kPlace, tree.root()));
    return lapilli::process::run(spec);
}

// Replays every recorded case whose command is `command` and returns the number of runs.
std::size_t replay(std::string_view command) {
    const auto path =
        lapilli::fs::from_utf8(__FILE__).parent_path().parent_path() / "golden/07/cli.json";
    const auto golden = lapilli::json::parse(
        lapilli::fs::read_file_or_throw(path, lapilli::unlimited), {.max_bytes = 1U << 24});
    std::size_t runs = 0;
    for (const auto& row : golden.at("cases")) {
        if (row.at("steps").at(0).at("argv").at(0) != lapilli::Json(command)) continue;
        const TestTree tree;
        write_all(tree, "", golden.at("base"));
        write_all(tree, "market/", row.at("files"));
        for (const auto& step : row.at("steps")) {
            const auto before = snapshot(tree);
            const auto result = run(tree, step.at("argv"), row.at("env"));
            const Json actual = {{"stdout", masked(result.out, tree)},
                                 {"stderr", masked(result.err, tree)},
                                 {"exitCode", result.exit_code},
                                 {"wrote", changes(before, tree)}};
            for (const auto& [key, value] : actual.items()) {
                if (value == step.at(key)) continue;
                std::cerr << step.at("argv").dump() << ' ' << key << "\n  native " << value.dump()
                          << "\n  node   " << step.at(key).dump() << '\n';
                throw lapilli::test::Failure("a command differs from Node");
            }
            ++runs;
        }
    }
    return runs;
}

LAPILLI_TEST("screens prints every recorded variant") { LAPILLI_CHECK_EQ(replay("screens"), 8U); }
LAPILLI_TEST("entrypoints prints every recorded variant") {
    LAPILLI_CHECK_EQ(replay("entrypoints"), 19U);
}
LAPILLI_TEST("integral prints every recorded variant") {
    LAPILLI_CHECK_EQ(replay("integral"), 40U);
}
LAPILLI_TEST("trace prints and writes every recorded variant") {
    LAPILLI_CHECK_EQ(replay("trace"), 30U);
}
LAPILLI_TEST("export-graph writes every recorded variant") {
    LAPILLI_CHECK_EQ(replay("export-graph"), 12U);
}
} // namespace
