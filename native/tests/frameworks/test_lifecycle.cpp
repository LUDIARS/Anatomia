#include "frameworks/unity/lifecycle.hpp"
#include "project/profile.hpp"

#include <lapilli/test/check.hpp>

namespace anatomia::frameworks::unity {
namespace {
constexpr auto kEvents =
    "Unity callback signatures distinguish static methods and matching collision types";
LAPILLI_TEST(kEvents) {
    project::ProjectProfile profile{project::ProjectKind::Unity, project::GraphViewMode::Class};
    std::vector<FileNode> files(1);
    files.front().types =
        std::vector<TypeDecl>{{"Player", {"Entity"}, {}, "main.cs", {}},
                              {"Entity", {"Player", "MonoBehaviour"}, {}, "entity.cs", {}},
                              {"Player", {}, {}, "unrelated.cs", {}}};
    std::vector<FunctionNode> functions;
    auto add = [&](const std::string& name, const std::string& signature,
                   std::vector<ParamInfo> params) {
        FunctionNode fn;
        fn.id = AnchorId{std::to_string(functions.size())};
        fn.name = name;
        fn.enclosing_type = "Player";
        fn.signature = signature;
        fn.params = std::move(params);
        fn.source_range.file_path = "main.cs";
        functions.push_back(std::move(fn));
    };
    add("Start", "void Start()", {});
    add("Update", "public　static void Update()", {});
    add("OnCollisionEnter", "", {{"c", "Collision", {}}});
    add("OnCollisionEnter", "", {{"c", "Collider", {}}});
    add("OnCollisionExit", "", {});
    add("OnTriggerEnter", "", {});
    add("OnRenderImage", "", {{"a", "RenderTexture", {}}, {"b", "RenderTexture", {}}});
    add("OnApplicationPause", "", {{"paused", std::nullopt, {}}});
    add("OnApplicationPause", "", {{"paused", "bool", {}}});
    LAPILLI_CHECK(resolve_unity_lifecycle_functions({files, functions, nullptr}).empty());
    const auto resolved = resolve_unity_lifecycle_functions({files, functions, &profile});
    LAPILLI_CHECK_EQ(resolved.size(), 5U);
    for (const auto* anchor : {"0", "2", "4", "6", "7"})
        LAPILLI_CHECK(resolved.has(AnchorId{anchor}));
    LAPILLI_CHECK(unity_lifecycle_phase("Awake") == UnityLifecyclePhase::Initialization);
    LAPILLI_CHECK(unity_lifecycle_phase("OnDestroy") == UnityLifecyclePhase::Teardown);
    LAPILLI_CHECK(!unity_lifecycle_phase("toString"));
}
} // namespace
} // namespace anatomia::frameworks::unity
