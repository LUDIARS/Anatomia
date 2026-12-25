#include "../fs/test_tree.hpp"

#include <lapilli/json.hpp>
#include <lapilli/process.hpp>
#include <lapilli/text.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace {
using anatomia::fs::test::TestTree;

lapilli::process::Result run_stats(const std::vector<std::string>& args,
                                   const std::string& path = std::string{}) {
    lapilli::process::Spec spec;
    spec.argv = {"./anatomia", "cache-stats"};
    spec.argv.insert(spec.argv.end(), args.begin(), args.end());
    spec.env = {{"ANATOMIA_VESTIGIUM", "0"}, {"ANATOMIA_CACHE_LOG", path}};
    spec.env_remove = {"ANATOMIA_COST_MODEL", "ANATOMIA_COST_INPUT_PER_MTOK",
                       "ANATOMIA_COST_OUTPUT_PER_MTOK", "ANATOMIA_COST_CALL_INPUT_TOKENS",
                       "ANATOMIA_COST_CALL_OUTPUT_TOKENS"};
    return lapilli::process::run(spec);
}

std::string reference(std::string_view name) {
    const auto root = lapilli::fs::from_utf8(__FILE__).parent_path().parent_path();
    return lapilli::fs::read_file_or_throw(root / "ref-cache" / lapilli::fs::from_utf8(name),
                                           lapilli::unlimited);
}

constexpr auto kNodeCli =
    "real CLI reproduces each Node cache-stats stdout byte, exit status and stderr";
LAPILLI_TEST(kNodeCli) {
    const TestTree tree;
    const auto path = lapilli::fs::to_utf8(tree.file("使用 記録.jsonl"));
    const auto cases = lapilli::json::parse(reference("stats.inputs"));
    std::size_t count = 0;
    for (const auto& row : lapilli::text::split(reference("stats.golden"), '\n')) {
        if (row.empty()) continue;
        const auto entry = lapilli::json::parse(row);
        const auto key = entry.at("key").get<std::string>();
        tree.write("使用 記録.jsonl", cases.at(key).get<std::string>());
        std::vector<std::string> args = {"--log", path};
        if (entry.at("json").get<bool>()) args.emplace_back("--json");
        const auto result = run_stats(args);
        LAPILLI_CHECK_EQ(result.exit_code, 0);
        LAPILLI_CHECK(result.err.empty());
        LAPILLI_CHECK_EQ(result.out, entry.at("stdout").get<std::string>());
        ++count;
    }
    LAPILLI_CHECK_EQ(count, 20U);
}

constexpr auto kSplitString = "an unused split string cannot change CLI counts, cost or display";
LAPILLI_TEST(kSplitString) {
    const TestTree tree;
    const auto path = lapilli::fs::to_utf8(tree.file("events"));
    const auto input =
        lapilli::json::parse(reference("stats.inputs")).at("mixed").get<std::string>();
    std::string rows;
    for (const auto& row : lapilli::text::split(input, '\n')) {
        if (row.empty()) continue;
        LAPILLI_CHECK(row.starts_with('{'));
        rows += R"({"note":"朝\ud83c",)" + row.substr(1) + "\n";
    }
    tree.write("events", rows);
    std::size_t compared = 0;
    for (const auto& row : lapilli::text::split(reference("stats.golden"), '\n')) {
        if (row.empty()) continue;
        const auto sample = lapilli::json::parse(row);
        if (sample.at("key") != "mixed") continue;
        std::vector<std::string> args;
        if (sample.at("json").get<bool>()) args.emplace_back("--json");
        const auto result = run_stats(args, path);
        LAPILLI_CHECK(result.ok() && result.err.empty());
        LAPILLI_CHECK_EQ(result.out, sample.at("stdout").get<std::string>());
        ++compared;
    }
    LAPILLI_CHECK_EQ(compared, 2U);
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(tree.file("events"), lapilli::unlimited),
                     rows);
}

constexpr auto kLogSelection =
    "log precedence, aliases, missing value and unsupported flags follow Node parsing";
LAPILLI_TEST(kLogSelection) {
    const TestTree tree;
    tree.write("large",
               std::string(1'100'000, ' ') + "\n" +
                   lapilli::json::parse(reference("stats.inputs")).at("mixed").get<std::string>());
    const auto path = lapilli::fs::to_utf8(tree.file("large"));
    const auto expected = run_stats({"-j"}, path);
    LAPILLI_CHECK(expected.ok());
    LAPILLI_CHECK(lapilli::json::parse(expected.out).at("global").at("gets").get<int>() > 0);
    LAPILLI_CHECK_EQ(run_stats({"-l", path, "-j", "--ignore"}, "other").out, expected.out);
    LAPILLI_CHECK_EQ(run_stats({"-j", "--log", "unused", "-l"}, path).out, expected.out);
    const auto missing = run_stats({});
    LAPILLI_CHECK_EQ(missing.exit_code, 1);
    LAPILLI_CHECK(missing.err.empty());
    LAPILLI_CHECK_EQ(missing.out,
                     "no transcript: set ANATOMIA_CACHE_LOG (and run verify/analyze via MCP) or "
                     "pass --log <path.jsonl>\n");
    LAPILLI_CHECK_EQ(run_stats({"-l", ""}, path).exit_code, 1);
    const auto unreadable =
        run_stats({"--json", "--log", lapilli::fs::to_utf8(tree.file("no-file"))});
    LAPILLI_CHECK(unreadable.ok());
    LAPILLI_CHECK_EQ(lapilli::json::parse(unreadable.out).at("global").at("gets"), 0);
}
} // namespace
