// Domain: domain-modeling
#pragma once

#include "knowledge/application/domain_application.hpp"
#include "knowledge/entrypoint/sync.hpp"
#include "knowledge/entrypoint/types.hpp"

namespace anatomia::knowledge {

// Keep inspection of the saved manifest separate from analysis and synchronization.
class EntryPointKnowledgeApplication {
public:
    // Share the project's domain application for access to the canonical state.
    EntryPointKnowledgeApplication(KnowledgeProjectPort port, DomainKnowledgeApplication domains);
    // Inspect the saved entry points without triggering analysis.
    [[nodiscard]] KnowledgeResult<EntryPointInspection> query() const;
    // Detect entry points, commit derived records and publish the projection.
    [[nodiscard]] KnowledgeResult<EntryPointSyncResult> sync();

private:
    KnowledgeProjectPort port_;
    DomainKnowledgeApplication domains_;
};

} // namespace anatomia::knowledge
