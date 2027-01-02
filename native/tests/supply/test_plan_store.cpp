// @spec feature: 保存した計画と実際の変更を突き合わせる
#include "knowledge/domain/ux_critical.hpp"
#include "plan_support.hpp"
#include "supply/gates/plan_conformance.hpp"
#include "supply/plan/json.hpp"
#include "supply/plan/store.hpp"
#include "supply/plan/ux_critical_bridge.hpp"

#include <chrono>
#include <filesystem>

namespace anatomia::supply {
namespace {
using namespace plan_test;

Plan plan_of(const Json& value) {
    auto plan = decode_plan(value);
    LAPILLI_CHECK(plan);
    LAPILLI_CHECK_EQ(text_of(encode_plan(*plan)), text_of(value));
    return *plan;
}

LAPILLI_TEST("Changed paths against the plan") {
    for (const auto& test : golden().at("conformance")) {
        const auto plan = plan_of(test.at("plan"));
        const auto changed = test.at("changed").get<std::vector<std::string>>();
        PlanConformanceOptions options;
        if (!test.at("repo").is_null()) options.repo = test.at("repo").get<std::string>();
        const auto result = evaluate_plan_conformance(plan, changed, options);
        const auto gate = plan_conformance_gate(plan, changed, options);
        if (test.contains("error")) {
            LAPILLI_CHECK(!result && !gate);
            LAPILLI_CHECK_EQ(result.error().message, test.at("error").get<std::string>());
            LAPILLI_CHECK_EQ(gate.error().message, test.at("error").get<std::string>());
            continue;
        }
        LAPILLI_CHECK(result && gate);
        const Json actual{{"pass", result->pass},
                          {"offPlan", result->off_plan},
                          {"undeclaredNewDomains", result->undeclared_new_domains},
                          {"onPlan", result->on_plan}};
        LAPILLI_CHECK_EQ(text_of(actual), text_of(test.at("result")));
        LAPILLI_CHECK(gate->gate == GateResult::Gate::PlanConformance && gate->anchors.empty());
        LAPILLI_CHECK_EQ(gate->pass, test.at("gate").at("pass").get<bool>());
        LAPILLI_CHECK_EQ(text_of(nullable(gate->suggestion)),
                         text_of(test.at("gate").at("suggestion")));
    }
    for (const auto& test : golden().at("names").at("planned"))
        LAPILLI_CHECK_EQ(
            matches_planned_path(test.at(0).get<std::string>(), test.at(1).get<std::string>()),
            test.at(2).get<bool>());
}

Json saved_row(const SavePlanResult& saved) {
    auto failed = Json::array();
    for (const auto& failure : saved.failed)
        failed.push_back({{"path", failure.path}, {"reason", failure.reason}});
    return {{"written", saved.written}, {"failed", std::move(failed)}};
}

// The node at the recorded address. Its last step may add a key.
void edit(Json& plan, const Json& at, const Json& value) {
    auto* node = &plan;
    for (const auto& step : at)
        node = step.is_number() ? &(*node)[step.get<std::size_t>()]
                                : &(*node)[step.get<std::string>()];
    *node = value;
}

LAPILLI_TEST("Stored plans") {
    const Workspace workspace;
    const auto& expected = golden().at("store");
    const auto repo = workspace.path("stored");
    const auto original = lapilli::json::parse(expected.at("text").get<std::string>());
    auto fresh = original;
    fresh.erase("storedForRepo");
    const auto plan = plan_of(fresh);
    const std::vector<PlanRepository> targets{{"shop", repo}, {"bakery", repo}};
    const auto saved = take(save_plan(plan, targets));
    LAPILLI_CHECK_EQ(workspace.masked(saved_row(saved)), text_of(expected.at("saved")));
    const auto file = take(plan_file_path(repo, plan.task_hash));
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(lapilli::fs::from_utf8(file), 1U << 20U),
                     expected.at("text").get<std::string>());
    LAPILLI_CHECK_EQ(text_of(encode_plan(take(load_plan(file)))), text_of(original));

    const auto edited = workspace.path("stored/edited.json");
    for (const auto& test : expected.at("edits")) {
        auto copy = original;
        edit(copy, test.at("at"), test.at("value"));
        workspace.tree().write("stored/edited.json", text_of(copy));
        const auto loaded = load_plan(edited);
        LAPILLI_CHECK_EQ(workspace.masked(loaded ? Json(nullptr) : Json(loaded.error().message)),
                         text_of(test.at("error")));
    }
    workspace.tree().write("stored/edited.json", "{");
    const auto invalid = load_plan(edited);
    LAPILLI_CHECK(!invalid);
    LAPILLI_CHECK_EQ(workspace.masked(invalid.error().message), text_of(expected.at("invalid")));

    const auto touch = [&](const std::filesystem::path& path, int seconds) {
        std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now() -
                                                   std::chrono::hours{1} +
                                                   std::chrono::seconds{seconds});
    };
    for (const auto& [name, seconds] :
         {std::pair{"b.json", 1000}, {"old.json", 0}, {"new.txt", 2000}}) {
        const auto rel = std::string{"stored/.anatomia/plan/"} + name;
        workspace.tree().write(rel, "{}");
        touch(workspace.tree().file(rel), seconds);
    }
    workspace.tree().write("stored/.anatomia/plan/a.json", "{}");
    std::filesystem::last_write_time(
        workspace.tree().file("stored/.anatomia/plan/a.json"),
        std::filesystem::last_write_time(workspace.tree().file("stored/.anatomia/plan/b.json")));
    touch(lapilli::fs::from_utf8(file), 500);
    LAPILLI_CHECK(!take(latest_plan_file(workspace.path("nowhere"))));
    LAPILLI_CHECK_EQ(workspace.masked(nullable(take(latest_plan_file(repo)))),
                     text_of(expected.at("latest").at(1)));
}

LAPILLI_TEST("Plan identifiers") {
    const auto& expected = golden().at("store");
    for (const auto& test : expected.at("hashes"))
        LAPILLI_CHECK_EQ(take(plan_hash(test.at("task").get<std::string>(),
                                        test.at("ids").get<std::vector<std::string>>())),
                         test.at("hash").get<std::string>());
    const auto rejected = plan_file_path("repo", "../x");
    LAPILLI_CHECK(!rejected);
    LAPILLI_CHECK_EQ(rejected.error().message, expected.at("badHash").get<std::string>());
}

LAPILLI_TEST("UX-critical domains from the knowledge log") {
    const Workspace workspace;
    const auto& expected = golden().at("critical");
    const auto shop = workspace.analyzed("shop");
    UxCriticalBridgeInput input{shop.repo_path, "shop", std::nullopt, {}, nullptr};
    for (const auto& detection : *shop.ctx->domains) {
        auto& row = input.detections.emplace_back();
        row.domain = detection.domain;
        for (const auto& anchor : detection.implementors) row.implementors.push_back(anchor.value);
    }
    LAPILLI_CHECK(!take(has_knowledge_log(shop.repo_path, "shop")));
    LAPILLI_CHECK(take(resolve_ux_critical_domain_names(input)).empty());

    const auto log = knowledge_log_path_for(shop.repo_path, "shop");
    LAPILLI_CHECK_EQ(workspace.masked(log), text_of(expected.at("paths").at(0)));
    // Node's path.join emits the host separator even with a slash-rooted input.
    auto expected_log = lapilli::fs::from_utf8(expected.at("paths").at(1).get<std::string>());
    LAPILLI_CHECK_EQ(knowledge_log_path_for("/repo/src", "shop", "/repo/knowledge"),
                     lapilli::fs::to_utf8(expected_log.make_preferred()));
    lapilli::fs::write_file(lapilli::fs::from_utf8(log), expected.at("log").get<std::string>());
    LAPILLI_CHECK(take(has_knowledge_log(shop.repo_path, "shop")));
    for (std::size_t at = 0; at < expected.at("surfaces").size(); ++at) {
        const auto& value = expected.at("surfaces").at(at);
        knowledge::UxCriticalSurface surface;
        if (!value.is_null()) {
            surface.entry_code_symbol_ids =
                value.at("entryCodeSymbolIds").get<std::vector<std::string>>();
            surface.screen_files = value.at("screenFiles").get<std::vector<std::string>>();
        }
        input.surface = value.is_null() ? nullptr : &surface;
        LAPILLI_CHECK_EQ(text_of(take(resolve_ux_critical_domain_names(input))),
                         text_of(expected.at("names").at(at)));
        input.surface = nullptr;
    }
    lapilli::fs::write_file(lapilli::fs::from_utf8(log), "{}\n");
    const auto broken = resolve_ux_critical_domain_names(input);
    LAPILLI_CHECK(!broken);
    LAPILLI_CHECK_EQ(broken.error().message, expected.at("error").get<std::string>());
}
} // namespace
} // namespace anatomia::supply
