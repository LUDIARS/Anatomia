#pragma once

#include "graph/build.hpp"

namespace anatomia::graph {
// Earlier alternatives take priority for a given target.
enum class DispatchVia { BaseCall, AbstractCall, UnresolvedCall };
// An implementation reachable through dynamic dispatch and its supporting evidence.
struct DispatchEvidence {
    AnchorId target;
    std::optional<AnchorId> base;
    std::optional<std::string> receiver_type;
    DispatchVia via = DispatchVia::BaseCall;
};
// Report dispatch evidence separately, without creating speculative call edges.
[[nodiscard]] std::vector<DispatchEvidence> resolve_override_dispatch(const CodeGraph& graph);
} // namespace anatomia::graph
