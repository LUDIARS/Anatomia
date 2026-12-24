// Domain: domain-modeling
#include "domains/workflow/apply_approved.hpp"
#include "domains/workflow/error.hpp"
#include "domains/workflow/file_rollback.hpp"
#include "domains/workflow/gate_a_approval.hpp"
#include "domains/workflow/gate_state.hpp"
#include "domains/workflow/keyed_mutex.hpp"
#include "domains/workflow/orphan_proposals.hpp"
#include "domains/workflow/spec_store.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <string>
#include <utility>
#include <variant>

namespace anatomia::domains {

using Write = std::function<WorkflowResult<std::string>()>;
static_assert(std::same_as<decltype(with_file_rollback({}, std::declval<const Write&>())),
                           WorkflowResult<std::string>>);
static_assert(
    std::same_as<decltype(with_domain_workflow_lock("", "", std::declval<const Write&>())),
                 WorkflowResult<std::string>>);
static_assert(noexcept(apply_gate_a_approval(std::declval<const ApplyGateAApprovalInput&>())));

constexpr auto kRollbackFailures =
    "a rollback can retain the original conflict and every restore failure";
LAPILLI_TEST(kRollbackFailures) {
    OrphanApprovalConflictError conflict;
    conflict.dimension = OrphanApprovalConflictError::Dimension::Spec;
    conflict.expected_snapshot_id = "old";
    conflict.actual_snapshot_id = "new";
    const FileRollbackError rollback{
        .operation_error = conflict,
        .restore_errors = {{WorkflowError::Io, "first"}, {WorkflowError::Io, "second"}}};
    WorkflowResult<DomainDiscoveryGateState> result = Unexpected(WorkflowFailure{rollback});
    LAPILLI_CHECK(!result.has_value());
    const auto& error = std::get<FileRollbackError>(result.error());
    const auto& cause = std::get<OrphanApprovalConflictError>(error.operation_error);
    LAPILLI_CHECK_EQ(cause.dimension, OrphanApprovalConflictError::Dimension::Spec);
    LAPILLI_CHECK_EQ(cause.expected_snapshot_id, "old");
    LAPILLI_CHECK_EQ(cause.actual_snapshot_id, "new");
    LAPILLI_CHECK_EQ(error.restore_errors.size(), 2U);
    LAPILLI_CHECK_EQ(error.restore_errors.at(1).message, "second");
}

} // namespace anatomia::domains
