// Domain: domain-modeling
#pragma once

#include "domains/authoring/types.hpp"
#include "domains/workflow/error.hpp"

#include <span>
#include <string>
#include <string_view>

namespace anatomia::domains {

// Pair the approved baseline with the corresponding ontology snapshot.
struct DomainDiscoveryGateState {
    static constexpr int kVersion = 1;
    std::string baseline_snapshot_id;
    std::string ontology_snapshot_id;
};

// Locate the project's persisted approval record.
[[nodiscard]] std::string domain_discovery_gate_path(std::string_view repo_root);
// Fingerprint the editable definitions used to validate an approval.
[[nodiscard]] WorkflowResult<std::string> editable_domains_snapshot_id(
    std::span<const EditableDomainDef> definitions);
// Persist both snapshot identities for later workflow checks.
[[nodiscard]] WorkflowResult<DomainDiscoveryGateState> save_gate_a_approval(
    std::string_view repo_root, std::string_view baseline_snapshot_id,
    std::span<const EditableDomainDef> definitions) noexcept;
// Require an existing approval that still matches the current ontology.
[[nodiscard]] WorkflowResult<DomainDiscoveryGateState> require_gate_a_approval(
    std::string_view repo_root, std::string_view ontology_dir) noexcept;

} // namespace anatomia::domains
