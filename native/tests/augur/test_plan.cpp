#include "augur/plan.hpp"
#include "common/environment.hpp"
#include "web/checkout.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/process.hpp>
#include <lapilli/test/check.hpp>

#include <chrono>
#include <iostream>
#include <string>
#include <variant>

namespace {
namespace augur = anatomia::augur;
using anatomia::web::test::Checkout;
using lapilli::Json;

Json outcome(const Json& item, const std::string& base) {
    const auto name = item.at("name").get<std::string>();
    const auto cli = augur::resolve_augur_cli(base + "/" + name);
    if (!cli)
        return {{"error",
                 {{"name", "AugurUnavailableError"},
                  {"message", cli.error().message},
                  {"augurDir", cli.error().augur_dir}}}};
    const auto plan = augur::request_augur_plan(
        item.at("request"),
        [&](const std::string&, const Json& request) { return augur::spawn_augur(*cli, request); });
    if (plan) return {{"value", *plan}};
    const auto& failed = std::get<augur::PlanFailed>(plan.error());
    return {{"error",
             {{"name", "AugurPlanFailedError"},
              {"message", failed.message},
              {"detail", failed.detail},
              {"exitCode", failed.exit_code ? Json(*failed.exit_code) : Json(nullptr)}}}};
}
} // namespace

constexpr auto kProcesses = "each way the Augur process can end";
LAPILLI_TEST(kProcesses) {
    const auto golden = lapilli::json::parse(
        lapilli::fs::read_file_or_throw("test-suggestions.json", std::size_t{4} << 20));
    const auto& committed = golden.at("processes");
    const auto host = anatomia::read_environment_variable("ANATOMIA_AUGUR_PROCESS_ORACLE");
    const auto recorded = host ? lapilli::json::parse(lapilli::fs::read_file_or_throw(
                                     lapilli::fs::from_utf8(*host), 1U << 20))
                               : committed;
    LAPILLI_CHECK_EQ(recorded.size(), committed.size());
    const Checkout checkout;
    const auto root = Checkout::root();
    const auto quoted_root = lapilli::json::stringify(Json(root));
    const auto encoded_root = quoted_root.substr(1, quoted_root.size() - 2);
    for (std::size_t i = 0; i != recorded.size(); ++i) {
        const auto& item = recorded.at(i);
        for (const auto* key : {"name", "script", "request"})
            LAPILLI_CHECK_EQ(item.at(key), committed.at(i).at(key));
        const auto name = item.at("name").get<std::string>();
        if (!item.at("script").is_null())
            checkout.write(name + "/bin/augur.mjs", item.at("script").get<std::string>());
        const auto actual = outcome(item, root);
        const std::string key = item.contains("value") ? "value" : "error";
        const auto marked = anatomia::web::test::replace_all(lapilli::json::stringify(actual),
                                                             encoded_root, "<CASE>");
        LAPILLI_CHECK_EQ(marked, lapilli::json::stringify(Json{{key, item.at(key)}}));
        std::cout << "  " << name << "\n";
    }
}

constexpr auto kNotStarted = "a missing Node and a run past its deadline";
LAPILLI_TEST(kNotStarted) {
    const Checkout checkout;
    checkout.write("bin/augur.mjs", "process.stdout.write('part'); setInterval(() => {}, 1000);\n");
    const auto cli = Checkout::root() + "/bin/augur.mjs";
    const auto missing = augur::spawn_augur(cli, Json::object(), {.node = "no-such-node"});
    LAPILLI_CHECK(!missing.ok && !missing.exit_code);
    LAPILLI_CHECK_EQ(missing.err, std::string("spawn no-such-node ENOENT"));
    const auto late =
        augur::spawn_augur(cli, Json::object(), {.timeout = std::chrono::milliseconds(1500)});
    LAPILLI_CHECK(!late.ok && !late.exit_code);
    LAPILLI_CHECK_EQ(late.err, std::string("\nAugur plan timed out"));
}
