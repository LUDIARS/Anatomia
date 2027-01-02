#include "../fs/test_tree.hpp"
#include "project/paths.hpp"
#include "spec/persist.hpp"
#include "spec/ratify.hpp"
#include "spec/stability.hpp"

#include <lapilli/process.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace anatomia::spec {
namespace {
using fs::test::TestTree;

lapilli::process::Spec cli_process(const TestTree& repo, const std::vector<std::string>& args) {
    lapilli::process::Spec process;
    process.argv = {lapilli::fs::to_utf8(std::filesystem::absolute("anatomia"))};
    process.argv.insert(process.argv.end(), args.begin(), args.end());
    process.cwd = repo.file("");
    process.env = {{"ANATOMIA_VESTIGIUM", "0"},
                   {"ANATOMIA_LINK_PROMOTE_STREAK", "1"},
                   {"ANATOMIA_HOME", repo.root()}};
    process.env_remove = {"ANATOMIA_PLUGIN_DIR", "ANATOMIA_BUILTIN_DOMAINS", "ANTHROPIC_API_KEY",
                          "OPENAI_API_KEY"};
    return process;
}
void expand_root(std::string& text, std::string_view token, const std::string& value) {
    std::size_t begin = 0;
    while ((begin = text.find(token, begin)) != std::string::npos) {
        text.replace(begin, token.size(), value);
        begin += value.size();
    }
}

void compare_command(const TestTree& repo, const Json& row, const std::string& criteria) {
    constexpr std::string_view kSource = "sample/src/market_orders.cpp";
    std::vector<std::string> args;
    row.at("argv").get_to(args);
    // The Node recorder takes the ratification source from links list on this host.
    const auto source = project::path::normalize(kSource);
    if (args.front() == "links" && args.at(1) == "ratify")
        std::ranges::replace(args, std::string(kSource), source);
    const auto result = lapilli::process::run(cli_process(repo, args));
    auto expected = row.at("out").get_ref<const std::string&>();
    const auto json_path = [](const std::string& value) {
        return lapilli::json::stringify(Json(value));
    };
    expand_root(expected, "\"<cwd>/rules\"", json_path(project::path::join(repo.root(), "rules")));
    expand_root(expected, "<cwd>/sample", project::path::join(repo.root(), "sample"));
    expand_root(expected, "\"<criteria>\"", json_path(criteria));
    if (args.front() == "links") {
        if (args.back() == "-j") {
            expand_root(expected, json_path(std::string(kSource)), json_path(source));
            constexpr std::string_view kStore = "sample/spec/data/spec-links.json";
            expand_root(expected, json_path(std::string(kStore)),
                        json_path(project::path::normalize(kStore)));
        } else if (args.at(1) == "list") {
            expand_root(expected, kSource, source);
        }
    }
    LAPILLI_CHECK_EQ(result.err, row.at("err").get_ref<const std::string&>());
    LAPILLI_CHECK_EQ(Json(result.exit_code), row.at("status"));
    LAPILLI_CHECK_EQ(result.out, expected);
}
constexpr auto kCommands = "replay the three real CLIs against Node stdout, stderr and exit codes";
LAPILLI_TEST(kCommands) {
    const TestTree repo;
    const auto tests = lapilli::fs::from_utf8(__FILE__).parent_path().parent_path();
    const auto criteria = tests.parent_path().parent_path() / "lib" / "aiformat";
    const auto cases = lapilli::json::parse(lapilli::fs::read_file_or_throw(
                                                tests / "golden" / "06" / "core.json", 10000))
                           .at("commands");
    for (const auto& [file, body] : cases.at("files").items())
        repo.write(file, body.get_ref<const std::string&>());
    LAPILLI_CHECK_EQ(cases.at("cases").size(), 10U);
    for (const auto& row : cases.at("cases")) {
        compare_command(repo, row, project::path::normalize(lapilli::fs::to_utf8(criteria)));
    }
}
void check_link_errors(const TestTree& repo) {
    const auto missing = lapilli::process::run(cli_process(repo, {"links", "ratify"}));
    LAPILLI_CHECK_EQ(missing.exit_code, 1);
    LAPILLI_CHECK(missing.out.starts_with("usage: anatomia links ratify"));
    const auto invalid = lapilli::process::run(cli_process(repo, {"links", "invalid"}));
    LAPILLI_CHECK_EQ(invalid.exit_code, 1);
    LAPILLI_CHECK(invalid.err.starts_with("anatomia: Unknown links action"));
    auto process = cli_process(repo, {"links", "candidates"});
    process.env.at(1).second = "0";
    const auto threshold = lapilli::process::run(process);
    LAPILLI_CHECK_EQ(threshold.exit_code, 1);
    LAPILLI_CHECK(threshold.err.contains("must be a positive integer"));
}
void register_example(const TestTree& repo) {
    const Json project{{"id", "example"},
                       {"name", "Example"},
                       {"rootPath", repo.root()},
                       {"addedAt", "2026-01-01T00:00:00.000Z"}};
    repo.write("projects.json", lapilli::json::stringify(
                                    Json{{"version", 1}, {"projects", Json::array({project})}}));
}
constexpr auto kModes =
    "stdin, explicit project and invalid or absent arguments use distinct paths";
LAPILLI_TEST(kModes) {
    const TestTree repo;
    repo.write("source.cpp", "int square(int value) { return value * value; }\n");
    auto process = cli_process(repo, {"code-check", "--files-from", "-"});
    process.stdin_data = "source.cpp\nremoved.hpp\nsource.cpp\n";
    const auto input = lapilli::process::run(process);
    LAPILLI_CHECK(input.ok());
    LAPILLI_CHECK_EQ(input.out, "1 file(s): 0 error(s), 0 warning(s), 0 info\n");
    check_link_errors(repo);
    register_example(repo);
    const auto list = lapilli::process::run(
        cli_process(repo, {"links", "list", "-p", "example", "--repo", "unused"}));
    LAPILLI_CHECK(list.ok());
    LAPILLI_CHECK_EQ(list.out, "(no spec links)\n");
}
constexpr auto kPromote = "stable proposals retain order, explicit links never promote";
LAPILLI_TEST(kPromote) {
    const std::vector<Link> links{{{"Z"}, "x", 0.8, LinkEvidence::Structural, {}},
                                  {{"a"}, "y", 0.6, LinkEvidence::Semantic, {}},
                                  {{"a"}, "x", 0.9, LinkEvidence::Structural, {}},
                                  {{"b"}, "x", 1, LinkEvidence::Explicit, {}},
                                  {{"c"}, "x", 0.5, LinkEvidence::Structural, {}}};
    LinkStabilityState state;
    for (const auto& link : links)
        state.set(link.from.value + "::" + link.to, {3, link.confidence, "one"});
    state.set("c::x", {2, 0.5, "one"});
    const auto result = promotion_candidates(state, links, 3);
    LAPILLI_CHECK(result);
    LAPILLI_CHECK_EQ(result->size(), 3U);
    LAPILLI_CHECK_EQ(result->front().link.to, "y");
    LAPILLI_CHECK_EQ(result->back().link.from.value, "Z");
    state.set("Z::x", {4, 0.8, "two"});
    const auto longer = promotion_candidates(state, links, 3);
    LAPILLI_CHECK(longer);
    LAPILLI_CHECK_EQ(longer->at(0).link.from.value, "Z");
}
constexpr auto kRatify = "reject missing endpoints and unknown clauses, merge repeated decrees";
LAPILLI_TEST(kRatify) {
    const TestTree repo;
    const auto root = repo.root();
    std::vector<SpecClause> clauses(1);
    clauses.front().id = "x";
    const auto missing = ratify_link({root, "", "x", {}, clauses});
    LAPILLI_CHECK(!missing && missing.error().code == SpecError::MissingEndpoints);
    const auto unknown = ratify_link({root, "a", "y", {}, clauses});
    LAPILLI_CHECK(!unknown && unknown.error().code == SpecError::UnknownClause);
    LAPILLI_CHECK(!std::filesystem::exists(repo.file(kSpecLinksRel)));
    for (const auto* name : {"a", "b", "a"}) {
        const auto result = ratify_link({root, name, "x", {}, clauses});
        LAPILLI_CHECK(result && !result->was_proposed && result->link.ratified.value_or(false));
    }
    const auto links = load_ratified_links(root);
    LAPILLI_CHECK(links);
    LAPILLI_CHECK_EQ(links->size(), 2U);
    repo.write(kSpecLinksRel, "{");
    const auto malformed = ratify_link({root, "c", "x", {}, clauses});
    LAPILLI_CHECK(!malformed && malformed.error().code == SpecError::MalformedLinks);
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(repo.file(kSpecLinksRel), 10), "{");
}
} // namespace
} // namespace anatomia::spec
