// Domain: delivery-surface
#pragma once

namespace anatomia::project {

enum class ProjectKind { Generic, Unity };
enum class GraphViewMode { Function, Class };

// Framework classification and the initial graph projection for this repository.
struct ProjectProfile {
    ProjectKind kind = ProjectKind::Generic;
    GraphViewMode default_graph_view = GraphViewMode::Function;
};

} // namespace anatomia::project
