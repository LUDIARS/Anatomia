// Domain: delivery-surface
#include "knowledge/application/manager_port.hpp"
#include "knowledge/application/scene_application.hpp"
#include "operations.hpp"
#include "service/contract.hpp"
#include "service/scene_source.hpp"

#include <algorithm>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace anatomia::service;
using namespace anatomia::service::test;
namespace knowledge = anatomia::knowledge;
using anatomia::project::AnalysisDesk;
using anatomia::project::DeskResult;
using portus::ChainState;
using Texts = std::vector<std::string>;

constexpr auto kOperation = static_cast<std::uint16_t>(OperationNumber::SceneGraphRead);

std::string add_shop(Operations& operations) {
    operations.tree.write("shop/src/routes.tsx",
                          "export const routes = <Route path=\"/settings\" "
                          "element={<SettingsScreen/>} />;\n");
    operations.tree.write("shop/src/screens/SettingsScreen.tsx",
                          "export default function SettingsScreen() { return null; }\n");
    operations.tree.write("shop/src/screens/HomeScreen.tsx",
                          "export default function HomeScreen() { navigate(\"/settings\"); "
                          "return null; }\n");
    return operations.add_project("shop");
}

// What a person does with the command or the screen: keep the derived scenes.
void store_scenes(const std::string& home, const std::string& project) {
    anatomia::project::ProjectManagerOptions options;
    options.home_dir = home;
    auto loaded = anatomia::project::ProjectManager::load(options);
    LAPILLI_CHECK(loaded);
    const auto manager = std::make_shared<anatomia::project::ProjectManager>(std::move(*loaded));
    const auto port = knowledge::knowledge_port_from_manager(manager, project);
    LAPILLI_CHECK(port);
    auto domains = knowledge::DomainKnowledgeApplication::create(*port);
    LAPILLI_CHECK(domains);
    const auto head = domains->state().value().head;
    const auto written = knowledge::SceneKnowledgeApplication(*port, std::move(*domains))
                             .sync({.confirm_sync = true, .expected_head = head});
    LAPILLI_CHECK(written);
}

std::string label_of(const Json& graph, const std::string& id) {
    for (const auto& scene : graph.at("scenes").items())
        if (scene.at("id").as_string() == id) return scene.at("label").as_string();
    return {};
}

Texts ids(const Json& graph) {
    Texts out;
    for (const auto& scene : graph.at("scenes").items()) out.push_back(scene.at("id").as_string());
    return out;
}
} // namespace

LAPILLI_TEST("scenes come from the code, then from the record, and live on when the code moves") {
    Operations operations;
    const auto project = add_shop(operations);
    const auto read = [&] {
        auto out = operations.run(kOperation, Json::object({{"project", project}}));
        LAPILLI_CHECK_EQ(out.state, ChainState::succeeded);
        return out;
    };
    const auto files = [&] {
        Texts out;
        for (const auto& entry :
             std::filesystem::recursive_directory_iterator(operations.tree.file("shop")))
            if (const auto path = lapilli::fs::to_utf8(entry.path()); !path.contains(".anatomia"))
                out.push_back(path);
        std::ranges::sort(out);
        return out;
    };

    const auto before = files();
    const auto derived = read();
    LAPILLI_CHECK_EQ(derived.data.at("basis").as_string(), "derived");
    const auto& revision = derived.data.at("sourceRevision").as_string();
    LAPILLI_CHECK(revision.starts_with("sha256:"));
    LAPILLI_CHECK_EQ(revision.size(), 71U);
    LAPILLI_CHECK_EQ(revision.find_first_not_of("0123456789abcdef", 7), std::string::npos);
    LAPILLI_CHECK(derived.data.at("knowledgeHead").is_null());
    LAPILLI_CHECK_EQ(derived.result("derive").at("added").as_number(), 2.0);
    const auto& graph = derived.result("graph");
    LAPILLI_CHECK_EQ(graph.at("scenes").items().size(), 2U);
    LAPILLI_CHECK_EQ(graph.at("edges").items().size(), 1U);
    const auto& edge = graph.at("edges").items().at(0);
    LAPILLI_CHECK_EQ(edge.at("kind").as_string(), "transitions");
    const auto home = edge.at("from").as_string();
    const auto settings = edge.at("to").as_string();
    LAPILLI_CHECK_EQ(label_of(graph, home), "HomeScreen");
    // The analysis keeps notes of its own there, like every other one.
    LAPILLI_CHECK(files() == before);

    std::filesystem::create_directories(operations.tree.file("shop/spec"));
    store_scenes(operations.home, project);
    const auto stored = read();
    LAPILLI_CHECK_EQ(stored.data.at("basis").as_string(), "canonical");
    LAPILLI_CHECK_EQ(stored.data.at("sourceRevision").as_string(),
                     derived.data.at("sourceRevision").as_string());
    LAPILLI_CHECK(!stored.data.at("knowledgeHead").is_null());
    LAPILLI_CHECK(!stored.units.contains("analysis"));
    LAPILLI_CHECK_EQ(ids(stored.result("graph")), ids(graph));
    LAPILLI_CHECK_EQ(stored.result("graph").at("edges").dump(), graph.at("edges").dump());

    std::filesystem::remove(operations.tree.file("shop/src/screens/SettingsScreen.tsx"));
    operations.tree.write("shop/src/routes.tsx", "export const routes = null;\n");
    operations.tree.write("shop/spec/data/scene-annotations/home.md",
                          "---\ntype: data\ntitle: \"Front\"\nservice: \"shop\"\n"
                          "x-anatomia:\n  kind: scene-annotation\n  scene-id: \"" +
                              home + "\"\n  label: \"Front\"\n---\n\n# Front\n");
    const auto moved = read();
    LAPILLI_CHECK_EQ(moved.data.at("basis").as_string(), "derived");
    LAPILLI_CHECK_EQ(moved.result("definitions").at("tombstones").as_number(), 1.0);
    LAPILLI_CHECK_EQ(moved.result("derive").at("removed").as_number(), 1.0);
    LAPILLI_CHECK_EQ(ids(moved.result("graph")), Texts{home});
    LAPILLI_CHECK_EQ(label_of(moved.result("graph"), home), "Front");
    const auto gone = operations.run(
        kOperation,
        Json::object({{"project", project}, {"scenes", Json::array({Json(settings)})}}));
    LAPILLI_CHECK_EQ(gone.data.at("failed").items().size(), 1U);
}

LAPILLI_TEST("a broken record fails, and code that changed after its analysis is not used") {
    Operations operations;
    const auto project = add_shop(operations);
    anatomia::project::AnalysisDeskOptions options;
    options.manager.home_dir = operations.home;
    AnalysisDesk desk(std::move(options));
    std::promise<DeskResult> promise;
    (void)desk.request(project, {.started = {}, .finished = [&promise](const DeskResult& result) {
                                     promise.set_value(result);
                                 }});
    const auto analysis = promise.get_future().get();
    LAPILLI_CHECK(analysis);
    const auto source = make_scene_source(desk);
    const auto registered = *desk.find(project);
    LAPILLI_CHECK_EQ(source.derive(registered, **analysis, {}).value().scenes.size(), 2U);
    operations.tree.write("shop/src/screens/HomeScreen.tsx",
                          "export default function HomeScreen() { return null; }\n");
    const auto changed = source.derive(registered, **analysis, {});
    LAPILLI_CHECK(!changed && changed.error() == SceneProblem::SourceChanged);

    std::filesystem::create_directories(operations.tree.file("shop/spec"));
    store_scenes(operations.home, project);
    LAPILLI_CHECK(source.read(registered).value().present);
    std::size_t broken = 0;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(operations.tree.file("shop"))) {
        if (entry.path().filename() != "scene-manifest.json") continue;
        std::filesystem::resize_file(entry.path(), 5);
        ++broken;
    }
    LAPILLI_CHECK_EQ(broken, 1U);
    const auto unread = source.read(registered);
    LAPILLI_CHECK(!unread && unread.error() == SceneProblem::Unreadable);
}
