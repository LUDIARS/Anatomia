#include "../knowledge/derive_cases.hpp"
#include "integral/scene.hpp"
#include "scenes/from_screens.hpp"
#include "scenes/store.hpp"

#include <algorithm>

namespace anatomia::scenes {
namespace {
namespace cases = knowledge::cases;
void check_scenes(const std::vector<integral::SceneRef>& actual, const Json& expected) {
    LAPILLI_CHECK_EQ(actual.size(), expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i) {
        const auto& item = expected.at(i);
        LAPILLI_CHECK_EQ(actual.at(i).id, cases::field(item, "id"));
        LAPILLI_CHECK_EQ(actual.at(i).label.value(), cases::field(item, "label"));
        LAPILLI_CHECK(actual.at(i).domains == item.at("domains").get<std::vector<std::string>>());
    }
}

constexpr auto kEditScenes =
    "project duplicate screen names, save in sorted order and read edited scenes";
LAPILLI_TEST(kEditScenes) {
    cases::Directory dir;
    const auto root = lapilli::fs::to_utf8(dir.scratch_path());
    const auto row = cases::derive_fixture().at("manual");
    LAPILLI_CHECK(load_scenes(root, "demo").value().empty());
    auto scenes = scenes_from_screen_graph(cases::screen_fixture());
    check_scenes(scenes, row.at("screens"));
    std::ranges::reverse(scenes);
    LAPILLI_CHECK(save_scenes(root, "demo", scenes).has_value());
    const auto path = lapilli::fs::from_utf8(scenes_path(root, "demo"));
    LAPILLI_CHECK_EQ(cases::read_bytes(path), cases::field(row, "bytes"));
    check_scenes(load_scenes(root, "demo").value(), row.at("loaded"));
    scenes.at(0).label = "編集済み";
    LAPILLI_CHECK(save_scenes(root, "demo", scenes).has_value());
    const auto edited = load_scenes(root, "demo").value();
    LAPILLI_CHECK_EQ(edited.at(0).label.value(), "編集済み");
    for (const auto content : {"{", "null", R"({"version":0,"scenes":[]})"}) {
        lapilli::fs::write_file(path, content);
        LAPILLI_CHECK(load_scenes(root, "demo").value().empty());
    }
}
} // namespace
} // namespace anatomia::scenes
