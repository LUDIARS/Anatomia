// Domain: domain-modeling
#include "modules/build.hpp"
#include "modules/cohesion.hpp"
#include "modules/evaluate.hpp"
#include "modules/types.hpp"

#include <lapilli/test/check.hpp>

#include <type_traits>
#include <utility>

namespace anatomia::modules {

static_assert(std::is_same_v<decltype(build_modules({})), std::vector<ModuleUnit>>);
static_assert(std::is_same_v<decltype(module_index({})), ModuleIndex>);
static_assert(std::is_same_v<decltype(evaluate_modules_from_graph(
                                 std::declval<const graph::CodeGraphQuery&>(), {})),
                             Expected<GraphModuleEvaluation, ModuleError>>);

constexpr auto kModuleAnchors =
    "module results keep the directory partition and index by full anchor";
LAPILLI_TEST(kModuleAnchors) {
    GraphModuleEvaluation result;
    result.index.set(AnchorId{"0001"}, "dir/b");
    result.index.set(AnchorId{"1"}, "dir/a");
    LAPILLI_CHECK(result.evaluation.granularity == ModuleGranularity::Dir);
    LAPILLI_CHECK_EQ(result.index.size(), 2U);
    LAPILLI_CHECK_EQ(result.index.begin()->first.value, "0001");
    LAPILLI_CHECK_EQ(result.index.get_copy(AnchorId{"1"}), "dir/a");
    const ModuleCohesion empty;
    LAPILLI_CHECK_EQ(empty.cohesion, 1);
}

} // namespace anatomia::modules
