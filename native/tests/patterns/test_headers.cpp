// Domain: static-anatomy
#include "patterns/detect.hpp"

#include <lapilli/test/check.hpp>

#include <type_traits>
#include <utility>

namespace anatomia::patterns {

static_assert(std::is_same_v<decltype(scan_for_patterns({}, {}, {}, ".")),
                             Expected<std::vector<AccessPattern>, PatternError>>);
static_assert(
    std::is_same_v<decltype(detect_access_patterns(std::declval<const core::AnalysisContext&>())),
                   Expected<std::vector<AccessPattern>, PatternError>>);

constexpr auto kFanOut = "missing fan-out data and a measured empty fan-out stay distinct";
LAPILLI_TEST(kFanOut) {
    ScanOptions opts;
    LAPILLI_CHECK(!opts.class_fan_out);
    opts.class_fan_out.emplace().set("Server", ClassFanOut{});
    const auto snapshot = opts;
    opts.class_fan_out.reset();
    LAPILLI_CHECK(snapshot.class_fan_out->has("Server"));
    LAPILLI_CHECK_EQ(snapshot.class_fan_out->get("Server")->distinct_callees, 0U);
    LAPILLI_CHECK(!snapshot.class_fan_out->has("Client"));
}

} // namespace anatomia::patterns
