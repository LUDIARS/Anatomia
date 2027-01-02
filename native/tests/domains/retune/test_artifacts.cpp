#include "core/analyze.hpp"
#include "domains/focused_testing/focused_testing.hpp"
#include "domains/retune/gather.hpp"
#include "domains/retune/load_taxonomy.hpp"
#include "domains/retune/screens.hpp"
#include "domains/retune/state.hpp"
#include "domains/retune/taxonomy_ops.hpp"
#include "domains/retune/taxonomy_store.hpp"
#include "fs/test_tree.hpp"
#include "retune_cases.hpp"
#include "screens/types.hpp"

#include <array>
#include <filesystem>
#include <utility>

namespace anatomia::domains::retune {
namespace {
using fs::test::TestTree;
using screens::ScreenGraph;
using screens::ScreenKind;
using screens::ScreenStack;
using Strings = std::vector<std::string>;

// Decode the Node input graph without invoking or simulating a detector.
ScreenGraph graph_input(const Json& input) {
    ScreenGraph graph;
    for (const auto& row : input.at("screens")) {
        auto& screen = graph.screens.emplace_back();
        screen.name = row.at("name").get<std::string>();
        screen.file = row.at("file").get<std::string>();
        screen.line = row.at("line");
        if (row.at("kind") == "page")
            screen.kind = ScreenKind::Page;
        else if (row.at("kind") == "scene")
            screen.kind = ScreenKind::Scene;
        else {
            LAPILLI_CHECK(row.at("kind") == "menu");
            screen.kind = ScreenKind::Menu;
        }
        if (row.at("stack") == "web")
            screen.stack = ScreenStack::Web;
        else if (row.at("stack") == "unity")
            screen.stack = ScreenStack::Unity;
        else {
            LAPILLI_CHECK(row.at("stack") == "native");
            screen.stack = ScreenStack::Native;
        }
        if (row.contains("route")) screen.route = row.at("route").get<std::string>();
        screen.contains = row.at("contains").get<Strings>();
        if (row.contains("containsQualified"))
            screen.contains_qualified = row.at("containsQualified").get<Strings>();
        screen.navigates_to = row.at("navigatesTo").get<Strings>();
        screen.reason = row.at("reason").get<std::string>();
        screen.domains = row.at("domains").get<Strings>();
    }
    const auto& summary = input.at("summary");
    graph.summary.total = summary.at("total");
    graph.summary.edges = summary.at("edges");
    for (const auto& [name, n] : summary.at("byStack").items()) graph.summary.by_stack.set(name, n);
    for (const auto& [name, n] : summary.at("byKind").items()) graph.summary.by_kind.set(name, n);
    return graph;
}

constexpr auto kGrounding =
    "Grounding reads optional documents and the first four headings in Node order";
LAPILLI_TEST(kGrounding) {
    const TestTree tree;
    const auto data = cases::read("artifacts.json");
    LAPILLI_CHECK(gather_purpose(tree.root()).empty());
    LAPILLI_CHECK(gather_spec_headings(tree.root()).empty());
    for (const auto& [file, bytes] : data.at("docs").items())
        tree.write(file, bytes.get<std::string>());
    std::filesystem::create_directory(tree.file("spec/feature/ignored.md"));
    cases::equal(gather_purpose(tree.root()), data.at("purpose"));
    cases::equal(gather_spec_headings(tree.root()), data.at("headings"));
}

void check_resolver(const TestTree& tree, const Json& lookups) {
    const auto resolver = load_taxonomy_resolver(tree.root());
    LAPILLI_CHECK(resolver);
    for (const auto& row : lookups) {
        const auto name = (*resolver)(row.at(0).get<std::string>(), row.at(1).get<std::string>());
        cases::equal(name ? Json(*name) : Json(nullptr), row.at(2));
    }
}

constexpr auto kProjection =
    "Screen projection, registration, history and all seven files match Node bytes";
LAPILLI_TEST(kProjection) {
    const TestTree tree;
    const auto data = cases::read("artifacts.json");
    const auto graph = graph_input(data.at("graph"));
    cases::equal(summarize_screens(graph), data.at("summary"));
    cases::equal(summarize_screens(graph, 2), data.at("limited"));
    LAPILLI_CHECK(summarize_screens(graph, 0).empty());
    ScreenGraph scene;
    scene.screens.push_back(graph.screens.at(7));
    LAPILLI_CHECK(!screens_to_domain_plan(scene));
    auto taxonomy = cases::membership(cases::read("taxonomy.json").at("membership"));
    taxonomy.domains.push_back(screens_to_domain_plan(graph).value());
    tree.write("spec/domains/prev.domain.json");
    tree.write("spec/domains/note.txt");
    const auto result = save_taxonomy(tree.root(), taxonomy);
    LAPILLI_CHECK(result);
    auto expected_dir = tree.file("spec/domains");
    LAPILLI_CHECK_EQ(result->ontology_dir, lapilli::fs::to_utf8(expected_dir.make_preferred()));
    LAPILLI_CHECK(!std::filesystem::exists(tree.file("spec/domains/prev.domain.json")));
    LAPILLI_CHECK(std::filesystem::exists(tree.file("spec/domains/note.txt")));
    cases::equal(result->written, data.at("written"));
    const auto loaded = load_taxonomy(tree.root(), taxonomy.project);
    LAPILLI_CHECK(loaded && *loaded);
    cases::equal(cases::taxonomy(**loaded), data.at("loaded"));
    check_resolver(tree, data.at("lookups"));
    const auto screens_file = persist_screen_graph(tree.root(), taxonomy.project, graph);
    LAPILLI_CHECK(screens_file);
    cases::equal(*screens_file, data.at("screenPath"));
    const auto prior = load_state(tree.root(), taxonomy.project);
    const auto at = data.at("at").get<std::string>();
    LAPILLI_CHECK(save_state(tree.root(), record_pass(prior, **loaded, at)));
    for (const auto& [path, bytes] : data.at("files").items())
        LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(tree.file(path), 1U << 20),
                         bytes.get<std::string>());
    const auto state = load_state(tree.root(), taxonomy.project);
    LAPILLI_CHECK_EQ(state.iterations, 1U);
    LAPILLI_CHECK_EQ(state.last_run_at.value(), at);
    LAPILLI_CHECK_EQ(state.history.at(0).modules, 7U);
    LAPILLI_CHECK_EQ(load_state(tree.root(), "different").iterations, 0U);
    tree.write(".anatomia/retune-state.json", "{");
    LAPILLI_CHECK(load_state(tree.root(), taxonomy.project).history.empty());
}

constexpr auto kLoad =
    "Preferred taxonomy, fallback, resolver lifetime and invalid identity diagnostics";
LAPILLI_TEST(kLoad) {
    const TestTree tree;
    const auto data = cases::read("artifacts.json");
    LAPILLI_CHECK(!load_taxonomy_resolver(tree.root()));
    LAPILLI_CHECK(!load_taxonomy(tree.root(), "x").value());
    tree.write("spec/data/b.taxonomy.json", lapilli::json::stringify(data.at("loaded")));
    const auto resolver = load_taxonomy_resolver(tree.root());
    LAPILLI_CHECK(resolver);
    tree.write("spec/data/a.taxonomy.json", R"({"project":"empty","domains":[]})");
    LAPILLI_CHECK(!load_taxonomy_resolver(tree.root()));
    LAPILLI_CHECK_EQ(load_taxonomy(tree.root(), "b").value().value().project, "Observatory");
    LAPILLI_CHECK_EQ(load_taxonomy(tree.root(), "none").value().value().project, "empty");
    for (const auto& row : data.at("failures")) {
        tree.write("spec/data/a.taxonomy.json", lapilli::json::stringify(row.at(0)));
        const auto bad = load_taxonomy(tree.root(), "a");
        LAPILLI_CHECK(!bad && bad.error().code == RetuneError::InvalidTaxonomy);
        cases::equal(bad.error().message, row.at(1));
        LAPILLI_CHECK(!load_taxonomy_resolver(tree.root()));
    }
    tree.write("spec/data/a.taxonomy.json", "{");
    LAPILLI_CHECK(!load_taxonomy(tree.root(), "a").value());
    LAPILLI_CHECK(!load_taxonomy_resolver(tree.root()));
    LAPILLI_CHECK_EQ((*resolver)("E:/repo/src/c/file.ts", "x").value(), "specific");
}

constexpr auto kBoundaries =
    "Validate names and file boundaries before deleting or creating any artifacts";
LAPILLI_TEST(kBoundaries) {
    const TestTree tree;
    tree.write("spec/domains/old.domain.json", "old");
    auto plan = empty_taxonomy("demo");
    plan.domains = {{"valid", "", {}}, {" UNASSIGNED ", "", {}}};
    const auto result = register_taxonomy(tree.root(), plan);
    LAPILLI_CHECK(!result && result.error().code == RetuneError::InvalidTaxonomy);
    plan.domains.back().name = "../escape";
    LAPILLI_CHECK(!save_taxonomy(tree.root(), plan));
    LAPILLI_CHECK(!persist_screen_graph(tree.root(), "../escape", {}));
    LAPILLI_CHECK(!std::filesystem::exists(tree.file("spec/data")));
    LAPILLI_CHECK(!std::filesystem::exists(tree.file("spec/domains/valid.domain.json")));
    tree.write(".anatomia", "occupied");
    LAPILLI_CHECK(!save_state(tree.root(), {}));
#ifndef _WIN32
    std::filesystem::create_directory_symlink(tree.file("spec/domains"), tree.file("spec/data"));
    LAPILLI_CHECK(!save_taxonomy(tree.root(), empty_taxonomy("demo")));
    LAPILLI_CHECK(!persist_screen_graph(tree.root(), "demo", {}));
#endif
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(tree.file("spec/domains/old.domain.json"), 64),
                     "old");
}

constexpr auto kAnalysis =
    "Analyze committed ownership and use the real implementor for focused testing";
LAPILLI_TEST(kAnalysis) {
    namespace focus = focused_testing;
    const TestTree tree;
    tree.write("src/lib/data.ts", "export function read(size: number) { return size + 1; }\n");
    auto plan = empty_taxonomy("demo");
    auto& domain = find_or_create_domain(plan, "storage", "Data access");
    add_dir(find_or_create_module(domain, "files", "Local storage"), "src/lib");
    LAPILLI_CHECK(save_taxonomy(tree.root(), plan));
    core::AnalyzeOptions options;
    options.quiet = true;
    const auto ctx = core::analyze(tree.root(), options);
    LAPILLI_CHECK(ctx && ctx->domains && ctx->domains->size() == 1);
    const auto& detected = ctx->domains->front();
    LAPILLI_CHECK_EQ(detected.domain, "storage");
    LAPILLI_CHECK_EQ(detected.implementors.size(), 1U);
    LAPILLI_CHECK_EQ(detected.implementors.front().value, ctx->functions.at(0).id.value().value);
    constexpr auto kHigh = focus::FocusPriority::High;
    const std::array policies{focus::DomainFocusPolicy{
        "storage", kHigh, {focus::FocusRisk::Contract}, {{"size", kHigh}}, std::nullopt}};
    const auto facts = focus::build_focused_testing_facts(*ctx, policies);
    LAPILLI_CHECK(facts);
    const auto& target = facts->domains.at(0).targets.at(0);
    LAPILLI_CHECK_EQ(target.symbol, "read");
    LAPILLI_CHECK_EQ(target.variables.at(0).name, "size");
    LAPILLI_CHECK(save_taxonomy(tree.root(), empty_taxonomy("demo")));
    const auto next = core::analyze(tree.root(), options);
    LAPILLI_CHECK(next && next->domains && next->domains->empty());
}
} // namespace
} // namespace anatomia::domains::retune
