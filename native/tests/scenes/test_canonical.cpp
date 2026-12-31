#include "integral/scene.hpp"
#include "knowledge/scene/types.hpp"
#include "scenes/canonical.hpp"
#include "scenes/store.hpp"

#include <lapilli/test/check.hpp>

namespace anatomia::scenes {
namespace {
constexpr auto kCanonical = "skip tombstones, overlay annotations and let manual scene entries win";
LAPILLI_TEST(kCanonical) {
    knowledge::SceneInspection input;
    knowledge::SceneInspection::Scene item;
    item.id = "a";
    item.label = "A";
    item.active_domain_ids = {"orders"};
    item.annotation.emplace().label = "Edited";
    input.scenes.push_back(item);
    item.id = "b";
    item.tombstone = true;
    input.scenes.push_back(item);
    const auto model = scene_model_from_inspection(input);
    LAPILLI_CHECK_EQ(model.scenes().size(), 1U);
    LAPILLI_CHECK_EQ(model.scenes().at(0).label.value(), "Edited");
    const std::vector<integral::SceneRef> manual{{"a", "Manual", {"account"}}};
    const auto merged = merge_scene_model(manual, model.scenes());
    LAPILLI_CHECK_EQ(merged.scenes().size(), 1U);
    LAPILLI_CHECK_EQ(merged.scenes().at(0).label.value(), "Manual");
    LAPILLI_CHECK_EQ(merged.scenes().at(0).domains.at(0), "account");
}
} // namespace
} // namespace anatomia::scenes
