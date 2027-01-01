#pragma once

#include "knowledge/domain/drift.hpp"
#include "knowledge/domain/gate_a.hpp"
#include "knowledge/domain/gate_b.hpp"
#include "knowledge/domain/gate_c.hpp"

#include <vector>

namespace anatomia::knowledge {

// Decode approvals which an adapter received as parsed JSON. Node hands the document over as it
// is, so a missing field shows up in a diagnostic as "undefined" and a wrong container fails with
// the message of the property access. A missing confirmation wins over everything after it.
[[nodiscard]] KnowledgeResult<GateAApproval> decode_gate_a(const Json& body);
[[nodiscard]] KnowledgeResult<GateBApproval> decode_gate_b(const Json& body);
[[nodiscard]] KnowledgeResult<GateCApproval> decode_gate_c(const Json& body);
// Decode the rows of a reconciliation request.
[[nodiscard]] KnowledgeResult<std::vector<DomainDriftInput>> decode_drift_inputs(
    const Json& inputs);

} // namespace anatomia::knowledge
