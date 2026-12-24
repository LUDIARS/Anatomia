// Domain: static-anatomy
#include "entrypoints/coloring.hpp"
#include "entrypoints/config.hpp"
#include "entrypoints/context.hpp"
#include "entrypoints/derive.hpp"
#include "entrypoints/detect.hpp"
#include "entrypoints/detectors/cli_command.hpp"
#include "entrypoints/detectors/event_handler.hpp"
#include "entrypoints/detectors/explicit.hpp"
#include "entrypoints/detectors/framework_lifecycle.hpp"
#include "entrypoints/detectors/http_route.hpp"
#include "entrypoints/detectors/index.hpp"
#include "entrypoints/detectors/process_main.hpp"
#include "entrypoints/detectors/scan.hpp"
#include "entrypoints/detectors/scheduled.hpp"
#include "entrypoints/detectors/screen.hpp"
#include "entrypoints/detectors/types.hpp"
#include "entrypoints/entrypoints_cli.hpp"
#include "entrypoints/symbols.hpp"
#include "entrypoints/types.hpp"

#include <lapilli/test/check.hpp>

#include <type_traits>
#include <utility>

namespace anatomia::entrypoints {

static_assert(std::is_same_v<decltype(&detect_explicit_config), Detector>);
static_assert(std::is_same_v<decltype(&detect_explicit_annotation), Detector>);
static_assert(std::is_same_v<decltype(&detect_process_main), Detector>);
static_assert(std::is_same_v<decltype(&detect_http_route), Detector>);
static_assert(std::is_same_v<decltype(&detect_cli_command), Detector>);
static_assert(std::is_same_v<decltype(&detect_event_handler), Detector>);
static_assert(std::is_same_v<decltype(&detect_scheduled), Detector>);
static_assert(std::is_same_v<decltype(&detect_framework_lifecycle), Detector>);
static_assert(std::is_same_v<decltype(&detect_screen), Detector>);
static_assert(std::tuple_size_v<decltype(detectors)> == 9);
static_assert(std::is_same_v<decltype(detectors), const std::array<Detector, 9>>);
static_assert(std::is_same_v<decltype(&cli::run_entry_points), decltype(&cli::cmd_entrypoints)>);
static_assert(std::is_same_v<decltype(nearest_entries_for(
                                 std::declval<const core::AnalysisContext&>(), std::nullopt)),
                             Expected<std::vector<NearestEntry>, EntryPointFailure>>);
static_assert(std::is_same_v<decltype(captures("", std::declval<js::Regex&>())),
                             Expected<std::vector<js::RegexMatch>, EntryPointFailure>>);
static_assert(noexcept(load_entry_point_config("")));
static_assert(noexcept(normalize_entry_point_config(std::declval<const Json&>())));

constexpr auto kEntryDefaults = "entry defaults are calls only at depth 64 without test files";
LAPILLI_TEST(kEntryDefaults) {
    const EntryPointConfig config{};
    LAPILLI_CHECK(!config.include_tests);
    LAPILLI_CHECK(config.include.empty());
    LAPILLI_CHECK(config.exclude.empty());
    LAPILLI_CHECK_EQ(config.traversal.edge_kinds, std::vector<EdgeKind>{EdgeKind::Calls});
    LAPILLI_CHECK_EQ(config.traversal.max_depth, 64);
    LAPILLI_CHECK_EQ(EntryPointGraph::kSchemaVersion, 1);
}

constexpr auto kEntryPaths =
    "one symbol can retain independent distances, parents and a dropped edge";
LAPILLI_TEST(kEntryPaths) {
    EntryPointGraph graph;
    auto& node = graph.nodes.emplace_back();
    node.distance.set("from-z", 1);
    node.distance.set("from-a", 2);
    node.via.set("from-a", "middle");
    node.frontier.push_back({.callee_name = "tick",
                             .receiver_type = std::nullopt,
                             .reason = UnresolvedReason::ExternalType});
    const auto snapshot = graph;
    node.distance.clear();
    LAPILLI_CHECK_EQ(snapshot.nodes.front().distance.begin()->first, "from-z");
    LAPILLI_CHECK_EQ(snapshot.nodes.front().distance.get_copy("from-a"), 2U);
    LAPILLI_CHECK_EQ(snapshot.nodes.front().via.get_copy("from-a"), "middle");
    LAPILLI_CHECK(!snapshot.nodes.front().frontier.front().receiver_type.has_value());
}

} // namespace anatomia::entrypoints
