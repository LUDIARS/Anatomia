#pragma once

#include "knowledge/application/domain_application.hpp"
#include "knowledge/application/service.hpp"
#include "knowledge/migration/types.hpp"
#include "knowledge/scene/sync.hpp"

namespace anatomia::knowledge {

// Records as the Node adapters print them: JSON.stringify keeps the insertion order of each object
// literal, which differs from the sorted keys of the canonical log and the generated files.
[[nodiscard]] Json encode(const KnowledgeStatusReport& status);
[[nodiscard]] Json encode(const KnowledgeTransactionDraft& draft);
[[nodiscard]] Json encode(const KnowledgeTransaction& transaction);
// A saved manifest is parsed from canonical bytes, so its keys and those of its scenes are sorted.
[[nodiscard]] Json encode(const SceneInspection& inspection);
[[nodiscard]] Json encode(const SceneSyncResult& result);
[[nodiscard]] Json encode(const GeneratedWriteResult& result);

[[nodiscard]] Json encode(const LegacyMigrationPlan& plan);
[[nodiscard]] Json encode(const LegacyMigrationApplyResult& result);

[[nodiscard]] Json encode(const DomainOrganizationView& view);
[[nodiscard]] Json encode(const DomainProposal& proposal);
[[nodiscard]] Json encode(const DomainAssignmentAction& action);
[[nodiscard]] Json encode(const SpecProposals& bundle);
[[nodiscard]] Json encode(const AssignmentProposal& bundle);
[[nodiscard]] Json encode(const ReconciliationProposals& bundle);
[[nodiscard]] Json encode(const ReviewNoteProposals& bundle);
[[nodiscard]] Json encode(const GateApplyResult& result);
// Gates B and C share one result type.
[[nodiscard]] Json encode(const GateBResult& result);

} // namespace anatomia::knowledge
