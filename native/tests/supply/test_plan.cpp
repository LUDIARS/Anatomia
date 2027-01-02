// @spec feature: 指示からドメイン計画を立てる（plan）
#include "domains/program/config.hpp"
#include "map/types.hpp"
#include "plan_support.hpp"
#include "project/paths.hpp"
#include "supply/gates/types.hpp"
#include "supply/plan/build.hpp"
#include "supply/plan/format.hpp"
#include "supply/plan/format_okf.hpp"
#include "supply/plan/json.hpp"
#include "supply/plan/layer_warnings.hpp"
#include "supply/plan/public_api.hpp"

#include <map>

namespace anatomia::supply {
namespace {
using namespace plan_test;

std::vector<PlanDomainCandidate> candidates() {
    std::vector<PlanDomainCandidate> out;
    for (const auto& row : golden().at("candidates"))
        out.push_back({row.at("repo"), row.at("name"), row.at("description"),
                       row.at("pathPatterns").get<std::vector<std::string>>(),
                       row.at("implementors").get<std::size_t>()});
    return out;
}

Json row(const PlanUnresolved& value) {
    return {{"repo", value.repo}, {"subject", value.subject}, {"reason", value.reason}};
}
template <class T>
Json rows(const std::vector<T>& values) {
    auto out = Json::array();
    for (const auto& value : values) out.push_back(row(value));
    return out;
}

PlanMapHints hints_for(const std::string& name, std::string_view task, std::string note) {
    std::vector<map::DomainMapHit> hits;
    for (const auto& value : golden().at("hits").at(name)) {
        auto& hit = hits.emplace_back();
        hit.project = value.at("project");
        hit.name = value.at("name");
        if (!value.at("coreDomain").is_null()) hit.core_domain = value.at("coreDomain");
        hit.score = value.at("score");
    }
    return from_hits(task, hits, {std::move(note)});
}

BuildPlanOptions options_for(const Json& test, std::vector<std::string>& prompts) {
    BuildPlanOptions options;
    if (test.contains("noLlm")) options.no_llm = test.at("noLlm").get<bool>();
    options.now = [] {
        using namespace std::chrono;
        return system_clock::time_point{sys_days{year{2026} / 9 / 5}} + 1h + 2min + 3s + 4ms;
    };
    options.llm.emplace();
    options.llm->llm = [&](std::string_view prompt) -> providers::ProviderResult<std::string> {
        prompts.emplace_back(prompt);
        if (test.contains("failure"))
            return Unexpected{
                providers::ProviderFailure{{}, test.at("failure").get<std::string>()}};
        return golden().at("answers").at(test.at("answer").get<std::string>()).get<std::string>();
    };
    if (test.contains("ux")) {
        options.ux_critical_domains.emplace();
        for (const auto& [id, names] : test.at("ux").items())
            options.ux_critical_domains->set(id, names.get<std::vector<std::string>>());
    }
    if (test.contains("hints"))
        options.map_hints =
            hints_for(test.at("hints"), test.at("task").get<std::string>(), "索引の注記");
    return options;
}

LAPILLI_TEST("Plans over analyzed repositories") {
    const Workspace workspace;
    std::map<std::string, PlanRepo> analyzed;
    std::vector<PlanRepo> all;
    for (const auto& [id, files] : golden().at("repos").items())
        all.push_back(analyzed.emplace(id, workspace.analyzed(id)).first->second);
    auto found = Json::array();
    for (const auto& value : take(collect_all_candidates(all)))
        found.push_back({{"repo", value.repo},
                         {"name", value.name},
                         {"description", value.description},
                         {"pathPatterns", value.path_patterns},
                         {"implementors", value.implementors}});
    LAPILLI_CHECK_EQ(text_of(found), text_of(golden().at("candidates")));
    for (const auto& test : golden().at("cases")) {
        std::vector<PlanRepo> repos;
        for (const auto& id : test.at("repos")) repos.push_back(analyzed.at(id));
        std::vector<std::string> prompts;
        const auto options = options_for(test, prompts);
        const auto plan = take(build_plan(test.at("task").get<std::string>(), repos, options));
        LAPILLI_CHECK_EQ(workspace.masked(encode_plan(plan)), text_of(test.at("plan")));
        LAPILLI_CHECK_EQ(format_plan(plan), test.at("markdown").get<std::string>());
        LAPILLI_CHECK_EQ(format_plan_okf(plan), test.at("okf").get<std::string>());
        LAPILLI_CHECK_EQ(text_of(prompts), text_of(test.at("prompts")));
    }
}

LAPILLI_TEST("Changed functions outside the tests") {
    const auto shop = Workspace{}.analyzed("shop");
    DiffInput input{shop.ctx->functions, shop.ctx->graph, nullptr, {}, {}, {}, {}, {}, {}, {}};
    input.changed.push_back(shop.ctx->functions.front());
    input.changed.back().id.reset();
    auto anchors = Json::array();
    for (const auto& anchor : changed_anchors(input)) anchors.push_back(anchor.value);
    auto names = Json::array();
    for (const auto& function : production_changed(input)) names.push_back(function.name);
    LAPILLI_CHECK_EQ(text_of(anchors), text_of(golden().at("changed").at("anchors")));
    LAPILLI_CHECK_EQ(text_of(names), text_of(golden().at("changed").at("production")));
}

LAPILLI_TEST("Prompt and recorded answers") {
    const auto known = candidates();
    LAPILLI_CHECK_EQ(build_decompose_prompt("注文 \"表\"", known),
                     golden().at("prompt").get<std::string>());
    for (const auto& test : golden().at("parses")) {
        const auto name = test.at("name").get<std::string>();
        const auto parsed =
            parse_decomposition(golden().at("answers").at(name).get<std::string>(), known);
        if (test.contains("error")) {
            LAPILLI_CHECK(!parsed);
            LAPILLI_CHECK_EQ(parsed.error().message, test.at("error").get<std::string>());
            continue;
        }
        LAPILLI_CHECK(parsed);
        const auto& expected = test.at("result");
        LAPILLI_CHECK_EQ(text_of(rows(parsed->unresolved)), text_of(expected.at("unresolved")));
        LAPILLI_CHECK_EQ(text_of(parsed->questions), text_of(expected.at("questions")));
        LAPILLI_CHECK_EQ(parsed->items.size(), expected.at("items").size());
        for (std::size_t at = 0; at < parsed->items.size(); ++at) {
            const auto& item = parsed->items[at];
            const auto& want = expected.at("items").at(at);
            LAPILLI_CHECK_EQ(item.domain, want.at("domain").get<std::string>());
            LAPILLI_CHECK_EQ(text_of(nullable(item.depends_on)), text_of(want.at("dependsOn")));
            LAPILLI_CHECK_EQ(text_of(item.needed_types), text_of(want.at("neededTypes")));
            LAPILLI_CHECK_EQ(item.source_id.value_or(""), want.value("sourceId", std::string{}));
            LAPILLI_CHECK_EQ(item.new_domain.has_value(), want.contains("newDomain"));
        }
    }
}

LAPILLI_TEST("Hints from ranked hits") {
    for (const auto& test : golden().at("hints")) {
        const auto hints = hints_for(test.at("name"), "注文", "n");
        auto targets = Json::array();
        for (const auto& target : hints.targets)
            targets.push_back({{"project", target.project}, {"domain", target.domain}});
        const Json actual{{"name", test.at("name")},           {"projects", hints.projects},
                          {"domainHints", hints.domain_hints}, {"targets", std::move(targets)},
                          {"questions", hints.questions},      {"notes", hints.notes}};
        LAPILLI_CHECK_EQ(text_of(actual), text_of(test));
    }
}

Json row(const PlanLayerWarning& value) {
    return {{"fromItemId", value.from_item_id},
            {"toItemId", value.to_item_id},
            {"fromLayer", value.from_layer},
            {"toLayer", value.to_layer},
            {"reason", value.reason}};
}

LAPILLI_TEST("Layer warnings between the items") {
    const fs::test::TestTree tree;
    std::vector<PlanItem> items;
    for (const auto& value : golden().at("warnings").at("items")) {
        auto& item = items.emplace_back();
        item.id = value.at("id");
        item.repo = value.at("repo");
        item.depends_on = value.at("dependsOn").get<std::vector<std::string>>();
        item.planned_paths = value.at("plannedPaths").get<std::vector<std::string>>();
    }
    for (const auto& test : golden().at("warnings").at("cases")) {
        tree.write(".anatomia/layers.json", text_of(test.at("config")));
        const auto config = take(domains::load_program_domain_config(tree.root()));
        auto layers = Json::array();
        for (const auto& item : items) layers.push_back(nullable(item_layer(config, item)));
        const auto analysis = build_plan_layer_warnings(items, config);
        auto warnings = Json::array();
        for (const auto& warning : analysis.warnings) warnings.push_back(row(warning));
        LAPILLI_CHECK_EQ(text_of(layers), text_of(test.at("layers")));
        LAPILLI_CHECK_EQ(text_of(warnings), text_of(test.at("warnings")));
        LAPILLI_CHECK_EQ(text_of(rows(analysis.unresolved)), text_of(test.at("unresolved")));
    }
}

LAPILLI_TEST("Names and paths") {
    const auto& names = golden().at("names");
    for (const auto& test : names.at("api")) {
        LAPILLI_CHECK_EQ(is_accessor_name(test.at(0).get<std::string>()), test.at(1).get<bool>());
        LAPILLI_CHECK_EQ(is_public_api_name(test.at(0).get<std::string>()), test.at(2).get<bool>());
    }
    for (const auto& test : names.at("tests"))
        LAPILLI_CHECK_EQ(is_test_file_path(test.at(0).get<std::string>()), test.at(1).get<bool>());
    for (const auto& test : names.at("relative")) {
        const auto root = test.at(0).get<std::string>();
        const auto file = test.at(1).get<std::string>();
        auto expected = test.at(2).get<std::string>();
        // Node treats the backslash in this input as a separator only on Windows.
        if constexpr (project::path::kSep == '\\') {
            if (root == "/repo/a" && file == "/repo/a\\b") expected = "b";
        }
        LAPILLI_CHECK_EQ(repo_relative(root, file), expected);
    }
}
} // namespace
} // namespace anatomia::supply
