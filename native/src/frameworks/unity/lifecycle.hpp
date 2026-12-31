#pragma once

#include "common/types.hpp"

#include <lapilli/ordered.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::project {
struct ProjectProfile;
} // namespace anatomia::project

namespace anatomia::frameworks::unity {

enum class UnityLifecyclePhase {
    Initialization,
    Editor,
    Focus,
    Physics,
    Update,
    Animation,
    Rendering,
    Teardown
};

// Resolved callback anchor, Unity event name, owner and lifecycle phase.
struct UnityLifecycleMatch {
    AnchorId anchor;
    std::string event;
    UnityLifecyclePhase phase;
    std::string owner_type;
};

// Borrowed from the caller for resolution. Files supply the declaring type ranges.
struct UnityLifecycleInput {
    const std::vector<FileNode>& files;
    const std::vector<FunctionNode>& functions;
    const project::ProjectProfile* project_profile = nullptr;
};

// Match Unity callbacks within the declaring types of the supplied project.
[[nodiscard]] lapilli::OrderedMap<AnchorId, UnityLifecycleMatch> resolve_unity_lifecycle_functions(
    const UnityLifecycleInput& input);
// Name a phase the way graph views and entry-point details spell it.
[[nodiscard]] std::string_view phase_name(UnityLifecyclePhase phase);
// Look up a Unity event name in the lifecycle phase table.
[[nodiscard]] std::optional<UnityLifecyclePhase> unity_lifecycle_phase(std::string_view name);

} // namespace anatomia::frameworks::unity
