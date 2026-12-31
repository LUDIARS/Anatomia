#include "knowledge/entrypoint/projection.hpp"

#include "knowledge/canonical_json.hpp"
#include "knowledge/manifest.hpp"
#include "knowledge/persistence.hpp"

namespace anatomia::knowledge {
KnowledgeResult<EntryPointProjection> build_entry_point_projection(
    const CanonicalEntryPointGraph& canonical, std::string_view knowledge_head) {
    try {
        EntryPointProjection result;
        result.manifest = {canonical.project_id, std::string{knowledge_head},
                           canonical.source_revision, canonical.definition_fingerprint,
                           canonical.graph};
        auto encoded = canonical_json(detail::entry_manifest_json(result.manifest));
        if (!encoded) return Unexpected{encoded.error()};
        encoded->push_back('\n');
        result.artifacts.push_back({"entrypoint-graph.json", std::move(*encoded),
                                    "entrypoint-graph:" + canonical.project_id});
        return result;
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Projection, ex.what());
    }
}
} // namespace anatomia::knowledge
