#include "domains/core/ontology.hpp"
#include "domains/retune/graph_stats.hpp"
#include "domains/retune/grouping.hpp"
#include "domains/retune/register.hpp"
#include "domains/retune/taxonomy_ops.hpp"
#include "domains/retune/validation.hpp"
#include "retune_cases.hpp"

#include <array>

namespace anatomia::domains::retune {
namespace {

constexpr auto kStats =
    "Node nearest ranks, positive threshold, representative cap and stable ties";
LAPILLI_TEST(kStats) {
    const auto data = cases::read("taxonomy.json");
    const auto input = cases::nodes(data.at("nodes"));
    cases::equal(node_size(2.5, 3, 4), data.at("size"));
    cases::equal(cases::directories(dir_stats(input)), data.at("dirs"));
    for (const auto& pair : data.at("split")) {
        const auto split = classify_by_size(input, pair.at(0));
        cases::equal(Json{{"threshold", split.threshold},
                          {"large", cases::summaries(split.large)},
                          {"small", cases::summaries(split.small)}},
                     pair.at(1));
    }
    LAPILLI_CHECK_EQ(percentile({}, 0.5), 0);
    LAPILLI_CHECK_EQ(classify_by_size(input).threshold,
                     data.at("split").at(3).at(1).at("threshold").get<double>());
    LAPILLI_CHECK(dir_stats({}).empty());
}

constexpr auto kNames = "Node compatibility decomposition, escaped paths and immediate files";
LAPILLI_TEST(kNames) {
    const auto data = cases::read("taxonomy.json");
    for (const auto& row : data.at("names"))
        cases::equal(kebab(row.at(0).get<std::string>()), row.at(1));
    for (const auto& row : data.at("paths")) {
        const auto path = row.at(0).get<std::string>();
        cases::equal(escape_regex(path), row.at(1));
        cases::equal(path_pattern_for_dir(path), row.at(2));
    }
    auto plan = empty_taxonomy("test");
    auto& domain = find_or_create_domain(plan, "View", "");
    auto& module = find_or_create_module(domain, "Graph", "Chart");
    add_dir(module, "src/a.b");
    add_dir(module, "src\\a.b/");
    LAPILLI_CHECK_EQ(module.paths.size(), 1U);
    const auto resolver = module_resolver(plan);
    LAPILLI_CHECK(resolver);
    plan.domains.clear();
    LAPILLI_CHECK_EQ((*resolver)("proj/src/a.b/f.ts", "").value(), "graph");
    LAPILLI_CHECK(!(*resolver)("src/a.b/sub/f.ts", ""));
    LAPILLI_CHECK(!(*resolver)("src/axb/f.ts", ""));
}

constexpr auto kAssignments = "Node ownership, literal fallback, UTF-16 specificity and counts";
LAPILLI_TEST(kAssignments) {
    const auto data = cases::read("taxonomy.json");
    const auto plan = cases::membership(data.at("membership"));
    const auto resolver = module_resolver(plan);
    LAPILLI_CHECK(resolver);
    for (const auto& row : data.at("matches")) {
        const auto path = row.at(0).get<std::string>();
        const auto name = row.at(1).get<std::string>();
        const auto owner = assign_node_to_module(plan, path, name);
        LAPILLI_CHECK(owner);
        const auto module = (*resolver)(path, name);
        Json selected;
        if (*owner) selected = {{"domain", (*owner)->domain}, {"module", (*owner)->module}};
        cases::equal(selected, row.at(2));
        cases::equal(module ? Json(*module) : Json(nullptr), row.at(3));
    }
    const auto counts = module_node_counts(plan, cases::nodes(data.at("nodes")));
    LAPILLI_CHECK(counts);
    Json rows = Json::array();
    for (const auto& [id, count] : *counts) rows.push_back(Json::array({id, count}));
    cases::equal(rows, data.at("counts"));
}

constexpr auto kDefs = "Definition filters and Markdown follow the Node registration projection";
// Compare the actual definition projection before and after editing the module list.
LAPILLI_TEST(kDefs) {
    const auto data = cases::read("taxonomy.json");
    auto plan = cases::membership(data.at("membership"));
    cases::equal(render_taxonomy_md(plan), data.at("markdown"));
    cases::equal(std::string(ontology_dir_rel), data.at("ontologyDir"));
    const auto defs = taxonomy_to_domain_defs(plan);
    LAPILLI_CHECK(defs);
    Json rows = Json::array();
    for (const auto& def : *defs) {
        LAPILLI_CHECK(def.membership && def.card_template && !def.role && !def.source_definition);
        LAPILLI_CHECK(def.preset_rules.empty() && def.template_rules.empty());
        Json filters = Json::array();
        for (const auto& filter : *def.membership) {
            LAPILLI_CHECK(filter.path_pattern.has_value() != filter.name_pattern.has_value());
            if (filter.path_pattern)
                filters.push_back(Json{{"pathPattern", *filter.path_pattern}});
            else
                filters.push_back(Json{{"namePattern", *filter.name_pattern}});
        }
        rows.push_back({{"name", def.name},
                        {"description", def.description},
                        {"presetRules", Json::array()},
                        {"templateRules", Json::array()},
                        {"membership", filters},
                        {"cardTemplate", *def.card_template}});
    }
    cases::equal(rows, data.at("defs"));
    const auto match = find_module(plan, "SYMBOL");
    LAPILLI_CHECK(match && match->domain.name == "view" && match->module.name == "symbol");
    LAPILLI_CHECK(!find_module(plan, "missing"));
    const std::array<std::string, 3> sources{"Specific", "symbol", "bucket"};
    LAPILLI_CHECK(merge_modules(plan, "view", "joined", "", sources));
    cases::equal(cases::taxonomy(plan), data.at("merged"));
    LAPILLI_CHECK(!merge_modules(plan, "view", "joined", "", sources));
    LAPILLI_CHECK(!split_domain(plan, "view", {}));
    cases::equal(cases::taxonomy(plan), data.at("merged"));
}

constexpr auto kReserved =
    "The sentinel is rejected before assignment, resolution and definition use";
LAPILLI_TEST(kReserved) {
    const auto data = cases::read("taxonomy.json");
    auto plan = cases::membership(data.at("membership"));
    plan.domains.push_back({" UNASSIGNED ", "", {}});
    const auto validation = assert_taxonomy_domain_names(plan);
    LAPILLI_CHECK(!validation && validation.error().code == RetuneError::InvalidTaxonomy);
    cases::equal(validation.error().message, data.at("invalid"));
    LAPILLI_CHECK(!taxonomy_to_domain_defs(plan));
    LAPILLI_CHECK(!domain_plan_to_def(plan.domains.back()));
    LAPILLI_CHECK(!module_resolver(plan));
    LAPILLI_CHECK(!assign_node_to_module(plan, "src/a", "read"));
    LAPILLI_CHECK(!unassigned_nodes(plan, {}));
    LAPILLI_CHECK(!module_node_counts(plan, cases::nodes(data.at("nodes"))));
    LAPILLI_CHECK(module_node_counts(plan, {}));
    LAPILLI_CHECK_EQ(to_string(validation.error().code), "invalid taxonomy");
}

} // namespace
} // namespace anatomia::domains::retune
