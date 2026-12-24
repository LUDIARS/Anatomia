// Domain: static-anatomy
#include "frameworks/unity/lifecycle.hpp"

#include <lapilli/test/check.hpp>

#include <type_traits>
#include <utility>

namespace anatomia::frameworks::unity {

static_assert(
    std::is_same_v<decltype(unity_lifecycle_phase("Update")), std::optional<UnityLifecyclePhase>>);
static_assert(std::is_same_v<decltype(resolve_unity_lifecycle_functions(
                                 std::declval<const UnityLifecycleInput&>())),
                             lapilli::OrderedMap<AnchorId, UnityLifecycleMatch>>);

constexpr auto kUnityInputs = "Unity resolution borrows the caller's file and function identities";
LAPILLI_TEST(kUnityInputs) {
    const std::vector<FileNode> files(1);
    const std::vector<FunctionNode> functions(1);
    const UnityLifecycleInput input{.files = files, .functions = functions};
    LAPILLI_CHECK_EQ(&input.files.front(), &files.front());
    LAPILLI_CHECK_EQ(&input.functions.front(), &functions.front());
    LAPILLI_CHECK(input.project_profile == nullptr);
}

} // namespace anatomia::frameworks::unity
