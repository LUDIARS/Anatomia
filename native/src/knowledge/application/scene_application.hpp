// Domain: domain-modeling
#pragma once

#include "knowledge/application/domain_application.hpp"
#include "knowledge/scene/sync.hpp"

#include <optional>
#include <string>

namespace anatomia::knowledge {

// Require explicit consent and a head precondition to synchronize scenes.
struct SceneSyncApproval {
    bool confirm_sync = false;
    std::optional<std::string> expected_head;
};

// Expose read-only inspection and a separate write path for project scenes.
class SceneKnowledgeApplication {
public:
    // Attach the project callbacks and its domain knowledge state.
    SceneKnowledgeApplication(KnowledgeProjectPort port, DomainKnowledgeApplication domains);
    // Read the scene manifest with annotations and freshness checks.
    [[nodiscard]] KnowledgeResult<SceneInspection> query() const;
    // Check consent and synchronize against the reviewed log head.
    [[nodiscard]] KnowledgeResult<SceneSyncResult> sync(const SceneSyncApproval& request);

private:
    KnowledgeProjectPort port_;
    DomainKnowledgeApplication domains_;
};

} // namespace anatomia::knowledge
