#pragma once

#include "common/types.hpp"
#include "domains/workflow/gate_a_approval.hpp"
#include "domains/workflow/orphan_proposals.hpp"

namespace anatomia::domains {

// The records Node stores and exports, with keys in the same order.
[[nodiscard]] Json to_json(const GeneratedDomainSpecDraft& spec);
[[nodiscard]] Json to_json(const OrphanDomainProposal& proposal);
[[nodiscard]] Json to_json(const DomainDiscoveryGateState& gate);
[[nodiscard]] Json to_json(const GateAReconcileSummary& summary);

} // namespace anatomia::domains
