// Domain: domain-modeling
#pragma once

#include "knowledge/artifact_writer.hpp"
#include "knowledge/entrypoint/types.hpp"
#include "knowledge/error.hpp"

#include <optional>
#include <string>

namespace anatomia::knowledge {

// Provide the derived graph and a revision callback to guard its publication.
struct EntryPointSyncRequest {
    CanonicalEntryPointGraph canonical;
    std::string knowledge_log_path;
    std::string generated_root;
    std::optional<std::string> expected_head;
    ReadSourceRevision read_current_source_revision;
};

// Distinguish a new log transaction from a projection-only refresh or failure.
struct EntryPointSyncResult {
    static constexpr bool kCanonicalCommitted = true;
    std::optional<KnowledgeTransaction> transaction;
    std::string knowledge_head;
    bool canonical_changed = false;
    EntryPointGraphManifest manifest;
    bool projections_stale = false;
    std::optional<GeneratedWriteResult> projection;
    std::optional<std::string> projection_error;
};

// Synchronize entry records and report any stale projection after commit.
[[nodiscard]] KnowledgeResult<EntryPointSyncResult> sync_canonical_entry_points(
    const EntryPointSyncRequest& request) noexcept;

} // namespace anatomia::knowledge
