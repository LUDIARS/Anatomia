// Domain: domain-modeling
#include "scenes/canonical.hpp"
#include "scenes/derive.hpp"
#include "scenes/error.hpp"
#include "scenes/from_screens.hpp"
#include "scenes/store.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <string>
#include <utility>

namespace anatomia::scenes {

static_assert(std::same_as<decltype(derive_scenes(std::declval<const core::AnalysisContext&>(),
                                                  std::declval<const screens::ScreenGraph&>())),
                           SceneResult<DerivedSceneGraph>>);
static_assert(noexcept(save_scenes("", "", {})));

constexpr auto kMaxDepth = "an explicit zero depth is distinguishable from unlimited reachability";
LAPILLI_TEST(kMaxDepth) {
    DeriveOptions options;
    LAPILLI_CHECK(!options.max_depth.has_value());
    options.max_depth = 0;
    LAPILLI_CHECK(options.max_depth.has_value());
    LAPILLI_CHECK_EQ(*options.max_depth, 0.0);
}

constexpr auto kSceneGraphCopy =
    "shallow domains, closure and resolved transitions survive a graph copy";
LAPILLI_TEST(kSceneGraphCopy) {
    DerivedSceneGraph graph;
    auto& scene = graph.scenes.emplace_back();
    scene.direct_domains = {"first"};
    scene.domains = {"first", "second"};
    scene.transitions = {"detail"};
    const auto copy = graph;
    scene.domains.clear();
    LAPILLI_CHECK_EQ(copy.scenes.front().direct_domains.size(), 1U);
    LAPILLI_CHECK_EQ(copy.scenes.front().domains.at(1), "second");
    LAPILLI_CHECK_EQ(copy.scenes.front().transitions.at(0), "detail");
}

} // namespace anatomia::scenes
