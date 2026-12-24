// Domain: domain-modeling
#include "screens/detect.hpp"
#include "screens/types.hpp"

#include <lapilli/test/check.hpp>

#include <type_traits>
#include <utility>

namespace anatomia::screens {

static_assert(std::is_same_v<decltype(scan_for_screens({}, {}, {}, ".")),
                             Expected<ScreenGraph, ScreenError>>);
static_assert(std::is_same_v<decltype(detect_screens(std::declval<const core::AnalysisContext&>())),
                             Expected<ScreenGraph, ScreenError>>);

constexpr auto kQualifiedChildren =
    "screen children preserve qualified collisions as well as bare names";
LAPILLI_TEST(kQualifiedChildren) {
    ScreenGraph graph;
    auto& parent = graph.screens.emplace_back();
    parent.stack = ScreenStack::Web;
    parent.kind = ScreenKind::Page;
    parent.contains = {"List"};
    LAPILLI_CHECK(!parent.contains_qualified);
    parent.contains_qualified.emplace() = {"a.tsx#List", "b.tsx#List"};
    const auto copy = graph;
    parent.contains_qualified.reset();
    LAPILLI_CHECK_EQ(copy.screens.front().contains.size(), 1U);
    LAPILLI_CHECK_EQ(copy.screens.front().contains_qualified->size(), 2U);
    LAPILLI_CHECK_EQ(copy.screens.front().contains_qualified->back(), "b.tsx#List");
}

} // namespace anatomia::screens
