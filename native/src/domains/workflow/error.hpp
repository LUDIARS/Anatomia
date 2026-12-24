// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace anatomia::domains {

// An approval precondition failed before the workflow could advance.
struct DomainDiscoveryGateError {
    std::string message;
};

// The reviewed Gate A snapshot differs from the currently loaded snapshot.
struct GateAApprovalConflictError : DomainDiscoveryGateError {
    static constexpr std::string_view kCode = "stale_domain_proposal";
    std::string expected_snapshot_id;
    std::string actual_snapshot_id;
};

// List protected domains requiring an explicit override.
struct GateAOverrideRequiredError : DomainDiscoveryGateError {
    static constexpr std::string_view kCode = "explicit_domain_override_required";
    std::vector<std::string> domains;
};

// Identify the changed analysis or spec snapshot for an orphan proposal.
struct OrphanApprovalConflictError : DomainDiscoveryGateError {
    enum class Dimension { Analysis, Spec };
    static constexpr std::string_view kCode = "stale_orphan_proposal";
    Dimension dimension{};
    std::string expected_snapshot_id;
    std::string actual_snapshot_id;
};

enum class WorkflowError : std::uint8_t { InvalidInput, Io, Digest, Model, Cache, Conflict };
// Return the stable diagnostic name for a workflow failure.
[[nodiscard]] std::string_view to_string(WorkflowError error) noexcept;

// Preserve the operation's detailed error for reporting and rollback.
struct WorkflowDiagnostic {
    WorkflowError code;
    std::string message;
};

using WorkflowCause =
    std::variant<WorkflowDiagnostic, DomainDiscoveryGateError, GateAApprovalConflictError,
                 GateAOverrideRequiredError, OrphanApprovalConflictError>;

// Retain both the original cause and each unsuccessful restore operation.
struct FileRollbackError {
    WorkflowCause operation_error;
    std::vector<WorkflowDiagnostic> restore_errors;
};

using WorkflowFailure = std::variant<WorkflowCause, FileRollbackError>;
template <class T>
using WorkflowResult = Expected<T, WorkflowFailure>;

} // namespace anatomia::domains
