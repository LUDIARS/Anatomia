// Domain: domain-modeling
#pragma once

#include "knowledge/error.hpp"
#include "knowledge/types.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::knowledge {

using ReadSourceRevision = std::function<KnowledgeResult<std::string>()>;
using ReadKnowledgeHead = std::function<KnowledgeResult<std::optional<std::string>>()>;

// Batch of generated files plus callbacks for rechecking the source and log head.
struct GeneratedWriteRequest {
    std::string generated_root;
    std::vector<GeneratedArtifact> artifacts;
    std::optional<std::string> knowledge_head;
    std::string source_revision;
    std::string source_fingerprint;
    double generator_schema = 1;
    double projection_schema = 1;
    ReadKnowledgeHead read_current_knowledge_head;
    ReadSourceRevision read_current_source_revision;
};

// Partition the affected paths by outcome alongside the new manifest.
struct GeneratedWriteResult {
    GeneratedManifest manifest;
    std::vector<std::string> written;
    std::vector<std::string> unchanged;
    std::vector<std::string> removed;
};

// Publish generated artifacts under the requested root with revision checks.
[[nodiscard]] KnowledgeResult<GeneratedWriteResult> write_generated_artifacts(
    const GeneratedWriteRequest& request) noexcept;

} // namespace anatomia::knowledge
