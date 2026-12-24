// Domain: domain-modeling
#pragma once

#include "knowledge/types.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::knowledge {

enum class LegacyArtifactKind { EditableDomain, DomainDef, Taxonomy, Screens, ManualScenes };

// Describe each candidate source, including absent files, for reproducible planning.
struct LegacyArtifactInventory {
    LegacyArtifactKind kind{};
    std::string path;
    bool exists = false;
    std::size_t record_count = 0;
    std::optional<std::string> content_hash;
};

// Identify the source and cause of an import that needs resolution.
struct LegacyMigrationConflict {
    enum class Code {
        DuplicateDomain,
        InvalidArtifact,
        UnmatchedManualScene,
        AnnotationCollision,
        StaleSceneManifest
    };
    Code code{};
    std::string path;
    std::string detail;
};

// Plan a human-authored annotation separately from canonical scene records.
struct LegacyAnnotationWrite {
    std::string scene_id;
    std::string path;
    std::string content;
};

// Pair proposed writes with the reviewed head, source fingerprint and unresolved conflicts.
struct LegacyMigrationPlan {
    static constexpr int kSchemaVersion = 1;
    static constexpr bool kOriginalsRetained = true;
    std::string project_id;
    std::optional<std::string> expected_head;
    std::string source_fingerprint;
    std::vector<LegacyArtifactInventory> inventory;
    KnowledgeTransactionDraft transaction_draft;
    std::vector<LegacyAnnotationWrite> annotation_writes;
    std::vector<LegacyMigrationConflict> conflicts;
    std::vector<std::string> warnings;
    bool can_apply = false;
};

// Require confirmation of the same source inventory and log head that were previewed.
struct LegacyMigrationApplyRequest {
    bool confirm_apply = false;
    std::string expected_source_fingerprint;
    std::optional<std::string> expected_head;
};

// Report the committed transaction and annotations while retaining legacy sources.
struct LegacyMigrationApplyResult {
    static constexpr bool kOriginalsRetained = true;
    KnowledgeTransaction transaction;
    std::vector<std::string> annotation_paths;
};

} // namespace anatomia::knowledge
