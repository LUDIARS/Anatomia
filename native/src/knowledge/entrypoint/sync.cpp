#include "knowledge/entrypoint/sync.hpp"

#include "knowledge/entrypoint/projection.hpp"
#include "knowledge/sync.hpp"

namespace anatomia::knowledge {
KnowledgeResult<EntryPointSyncResult> sync_canonical_entry_points(
    const EntryPointSyncRequest& request) noexcept {
    return detail::sync_graph<EntryPointSyncResult>(request, request.canonical, "entry-point",
                                                    "entry-point:" + request.canonical.project_id,
                                                    build_entry_point_projection);
}
} // namespace anatomia::knowledge
