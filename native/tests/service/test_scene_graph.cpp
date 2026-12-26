// Domain: delivery-surface
#include "operations.hpp"
#include "service/contract.hpp"
#include "service/scene_graph.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace anatomia::service;
using namespace anatomia::service::test;
using anatomia::Unexpected;
using anatomia::project::AnalysisDesk;
using anatomia::project::DeskAnalysis;
using anatomia::project::Project;
using portus::ChainState;
using portus::UnitStatus;
using Texts = std::vector<std::string>;
template <class T>
using Result = anatomia::Expected<T, SceneProblem>;

constexpr auto kOperation = static_cast<std::uint16_t>(OperationNumber::SceneGraphRead);
constexpr int kInvalid = static_cast<int>(ServiceError::InvalidArgument);

SceneRow scene(const std::string& id) {
    SceneRow out;
    out.id = id;
    out.label = "label of " + id;
    out.kind = "screen";
    out.origin = anatomia::knowledge::SceneDefinitionOrigin::Route;
    out.source_anchor = {
        .path = "src/a.ts", .start_line = 3, .end_line = 9, .detector = "route", .reason = "test"};
    return out;
}

// "s0000", "s0001" and so on, last first.
std::vector<SceneRow> scenes(int count) {
    std::vector<SceneRow> out;
    for (int i = count; i-- > 0;) {
        const auto digits = std::to_string(10'000 + i);
        out.push_back(scene("s" + digits.substr(1)));
    }
    return out;
}

std::vector<std::string> texts(const Json& rows, const char* key) {
    std::vector<std::string> out;
    for (const auto& row : rows.items()) out.push_back(row.at(key).as_string());
    return out;
}

// One project whose stored and derived scenes the test sets.
struct Scenes {
    anatomia::fs::test::TestTree tree;
    const std::string home = lapilli::fs::to_utf8(tree.file("home"));
    std::string project;
    Result<StoredScenes> stored = StoredScenes{};
    Result<SceneSet> derived = SceneSet{};
    std::unique_ptr<AnalysisDesk> desk;
    std::unique_ptr<Bench> bench;

    Scenes() {
        tree.write("shop/a.ts", "export function a() { return 1; }\n");
        project = add_project(tree, home, "shop");
        anatomia::project::AnalysisDeskOptions options;
        options.manager.home_dir = home;
        desk = std::make_unique<AnalysisDesk>(std::move(options));
        bench = std::make_unique<Bench>(
            offer_scene_graph(*desk, {.read = [this](const Project&) { return stored; },
                                      .derive = [this](const Project&, const DeskAnalysis&,
                                                       const StoredScenes&) { return derived; }}));
    }
    void store(std::vector<SceneRow> rows, std::vector<std::string> stale = {}) {
        StoredScenes out;
        out.present = true;
        out.source_revision = "sha256:stored";
        out.scenes = std::move(rows);
        out.stale_reasons = std::move(stale);
        out.knowledge_head = "head";
        stored = std::move(out);
    }
    [[nodiscard]] Outcome read(Json params = Json::object({})) const {
        params.set("project", project);
        return bench->run(kOperation, std::move(params));
    }
};
} // namespace

LAPILLI_TEST("stored scenes of the current code are shown without an analysis") {
    Scenes f;
    auto rows = scenes(5);
    rows[4].contained_scene_ids = {"s0001", "gone", "s0009"};
    rows[4].transition_scene_ids = {"s0002"};
    rows[4].annotation = {.scene_id = "s0000",
                          .label = "Home",
                          .description = std::string(1200, 'd'),
                          .review_note = {}};
    rows[4].active_domain_ids.assign(120, "domain:x");
    rows[4].reached_code_symbol_ids = {"code:1", "code:2"};
    rows[4].elements.push_back({.id = "element:1",
                                .label = "Button",
                                .source_anchor = rows[4].source_anchor,
                                .realized_by_code_symbol_ids = {}});
    rows.push_back(scene("gone"));
    rows.back().tombstone = true;
    f.store(std::move(rows));
    const auto out = f.read();
    LAPILLI_CHECK_EQ(out.state, ChainState::succeeded);
    LAPILLI_CHECK_EQ(out.data.at("basis").as_string(), "canonical");
    LAPILLI_CHECK_EQ(out.data.at("knowledgeHead").as_string(), "head");
    LAPILLI_CHECK(!out.units.contains("analysis") && !out.units.contains("derive"));
    LAPILLI_CHECK_EQ(out.result("definitions").at("total").as_number(), 5.0);
    LAPILLI_CHECK_EQ(out.result("definitions").at("tombstones").as_number(), 1.0);

    const auto& graph = out.result("graph");
    LAPILLI_CHECK_EQ(texts(graph.at("scenes"), "id"),
                     (Texts{"s0000", "s0001", "s0002", "s0003", "s0004"}));
    const auto& first = graph.at("scenes").items().at(0);
    LAPILLI_CHECK_EQ(first.at("label").as_string(), "Home");
    LAPILLI_CHECK_EQ(first.at("description").as_string().size(), 1000U);
    LAPILLI_CHECK_EQ(first.at("origin").as_string(), "route");
    LAPILLI_CHECK_EQ(first.at("anchor").at("startLine").as_number(), 3.0);
    // Edges to scenes that are gone or were never there stay out.
    LAPILLI_CHECK_EQ(texts(graph.at("edges"), "to"), (Texts{"s0001", "s0002"}));
    LAPILLI_CHECK_EQ(texts(graph.at("edges"), "kind"), (Texts{"contains", "transitions"}));

    const auto& detail = out.result("scene-detail:" + first.at("key").as_string());
    LAPILLI_CHECK_EQ(detail.at("id").as_string(), "s0000");
    LAPILLI_CHECK_EQ(detail.at("domains").items().size(), 100U);
    LAPILLI_CHECK(detail.at("truncated").as_bool());
    LAPILLI_CHECK_EQ(detail.at("reachedSymbols").as_number(), 2.0);
    LAPILLI_CHECK_EQ(texts(detail.at("elements"), "label"), (Texts{"Button"}));
}

LAPILLI_TEST("scenes of older code are derived again and compared with the stored ones") {
    Scenes f;
    f.store(scenes(3), {"source-revision-mismatch"});
    auto rows = scenes(4);
    rows.erase(rows.begin() + 3);
    f.derived = SceneSet{.source_revision = "sha256:now", .scenes = std::move(rows)};
    const auto out = f.read(Json::object({{"detail", false}}));
    LAPILLI_CHECK_EQ(out.state, ChainState::succeeded);
    LAPILLI_CHECK(out.result("manifest").at("stale").as_bool());
    LAPILLI_CHECK_EQ(out.data.at("basis").as_string(), "derived");
    LAPILLI_CHECK_EQ(out.data.at("sourceRevision").as_string(), "sha256:now");
    LAPILLI_CHECK_EQ(out.unit("analysis").status, UnitStatus::succeeded);
    const auto& derive = out.result("derive");
    LAPILLI_CHECK_EQ(derive.at("scenes").as_number(), 3.0);
    LAPILLI_CHECK_EQ(derive.at("added").as_number(), 1.0);
    LAPILLI_CHECK_EQ(derive.at("removed").as_number(), 1.0);

    // Without any record the scenes come from the code as well.
    f.stored = StoredScenes{};
    const auto fresh = f.read();
    LAPILLI_CHECK_EQ(fresh.state, ChainState::succeeded);
    LAPILLI_CHECK(!fresh.result("manifest").at("present").as_bool(true));
    LAPILLI_CHECK(fresh.result("manifest").at("staleReasons").items().empty());
    LAPILLI_CHECK(fresh.data.at("knowledgeHead").is_null());
}

LAPILLI_TEST("chosen scenes come with their details, and a missing one spares the others") {
    Scenes f;
    f.store(scenes(9));
    const auto out = f.read(
        Json::object({{"scenes", Json::array({"s0003", "s0001", "nope", "s0002", "s0008"})}}));
    LAPILLI_CHECK_EQ(out.state, ChainState::succeeded);
    LAPILLI_CHECK_EQ(texts(out.result("graph").at("scenes"), "id"),
                     (Texts{"s0001", "s0002", "s0003", "s0008"}));
    LAPILLI_CHECK_EQ(out.data.at("failed").items().size(), 1U);
    LAPILLI_CHECK_EQ(out.data.at("failed").items().at(0).as_string(), "nope");
    int succeeded = 0;
    int lost = 0;
    for (const auto& [name, unit] : out.units) {
        if (unit.name != "scene-detail") continue;
        if (unit.status == UnitStatus::succeeded) ++succeeded;
        if (unit.error && unit.error->kind == "scene-not-found") ++lost;
    }
    LAPILLI_CHECK_EQ(succeeded, 4);
    LAPILLI_CHECK_EQ(lost, 1);
}

LAPILLI_TEST("too many details fail the graph, which still shows its scenes") {
    Scenes f;
    f.store(scenes(40));
    const auto out = f.read();
    LAPILLI_CHECK_EQ(out.state, ChainState::failed);
    LAPILLI_CHECK_EQ(out.failure("graph"), "unit-limit");
    LAPILLI_CHECK_EQ(out.result("graph").at("scenes").items().size(), 40U);
    LAPILLI_CHECK_EQ(f.read(Json::object({{"detail", false}})).state, ChainState::succeeded);
}

LAPILLI_TEST("many scenes come in pages without a gap") {
    Scenes f;
    f.store(scenes(1200));
    std::vector<std::string> seen;
    std::vector<std::size_t> sizes;
    auto params = Json::object({{"detail", false}});
    for (int page = 0; page < 9; ++page) {
        const auto out = f.read(params);
        LAPILLI_CHECK_EQ(out.state, ChainState::succeeded);
        const auto ids = texts(out.result("graph").at("scenes"), "id");
        seen.insert(seen.end(), ids.begin(), ids.end());
        sizes.push_back(ids.size());
        const auto& next = out.data.at("next");
        if (next.is_null()) break;
        params.set("after", next);
    }
    LAPILLI_CHECK_EQ(sizes, (std::vector<std::size_t>{500, 500, 200}));
    LAPILLI_CHECK_EQ(seen.size(), 1200U);
    LAPILLI_CHECK(std::ranges::is_sorted(seen));
    LAPILLI_CHECK(std::ranges::adjacent_find(seen) == seen.end());
    const auto lost = f.read(Json::object({{"after", "nope"}}));
    LAPILLI_CHECK_EQ(lost.failure("graph"), "cursor-invalid");
}

LAPILLI_TEST("a page ends before the scene whose edges have no room") {
    Scenes f;
    auto rows = scenes(1500);
    for (auto& row : rows) {
        if (row.id > "s0002") continue;
        for (int i = 0; i < 1100; ++i)
            row.contained_scene_ids.push_back("s" + std::to_string(10'000 + i).substr(1));
    }
    f.store(std::move(rows));
    const auto out = f.read(Json::object({{"detail", false}}));
    LAPILLI_CHECK_EQ(out.state, ChainState::succeeded);
    LAPILLI_CHECK_EQ(out.result("graph").at("edges").items().size(), 1100U);
    LAPILLI_CHECK_EQ(out.data.at("next").as_string(), "s0000");
}

LAPILLI_TEST("a failed step says why and keeps what was read before it") {
    Scenes f;
    f.derived = Unexpected(SceneProblem::Conflict);
    const auto conflict = f.read();
    LAPILLI_CHECK_EQ(conflict.state, ChainState::failed);
    LAPILLI_CHECK_EQ(conflict.failure("derive"), "derive-conflict");
    LAPILLI_CHECK_EQ(conflict.failure("definitions"), "child-failed");
    LAPILLI_CHECK_EQ(conflict.unit("graph").status, UnitStatus::skipped);
    LAPILLI_CHECK(!conflict.result("manifest").at("present").as_bool(true));

    f.derived = Unexpected(SceneProblem::SourceChanged);
    const auto changed = f.read();
    LAPILLI_CHECK_EQ(changed.failure("derive"), "source-changed");
    LAPILLI_CHECK(changed.unit("derive").error->retryable);

    f.stored = Unexpected(SceneProblem::Unreadable);
    const auto gone = f.read();
    LAPILLI_CHECK_EQ(gone.failure("manifest"), "source-unreadable");
    LAPILLI_CHECK_EQ(gone.unit("definitions").status, UnitStatus::skipped);
}

LAPILLI_TEST("a list of scenes and a cursor do not go together") {
    const Scenes f;
    const auto both = f.read(Json::object({{"scenes", Json::array({"a"})}, {"after", "b"}}));
    LAPILLI_CHECK_EQ(both.code(), kInvalid);
    const auto twice = f.read(Json::object({{"scenes", Json::array({"a", "a"})}}));
    LAPILLI_CHECK_EQ(twice.code(), kInvalid);
}
