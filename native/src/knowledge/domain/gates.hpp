#pragma once
#include "domains/workflow/keyed_mutex.hpp"
#include "knowledge/domain/gate_c.hpp"
#include "knowledge/persistence.hpp"

namespace anatomia::knowledge::detail {
// Serialize a checked mutation while preserving the original knowledge failure.
template <class T, class Task>
KnowledgeResult<T> locked_write(std::string_view root, std::string_view scope, Task task) {
    std::optional<KnowledgeResult<T>> result;
    auto status = domains::with_domain_workflow_lock<std::monostate>(
        root, scope, [&]() -> domains::WorkflowResult<std::monostate> {
            result.emplace(task());
            return std::monostate{};
        });
    if (!status) {
        const auto& cause = std::get<domains::WorkflowCause>(status.error());
        return knowledge_failure(
            KnowledgeError::Io, std::visit([](const auto& error) { return error.message; }, cause));
    }
    return std::move(result.value());
}
// Recheck head after acquiring the repository lock.
[[nodiscard]] KnowledgeResult<KnowledgeGraph> gate_state(const std::string& path,
                                                         const std::optional<std::string>& expected,
                                                         std::string_view gate);
// Identify stale repeated approvals.
[[nodiscard]] bool already_approved(const KnowledgeGraph& state, const std::string& id);
// Hash sorted proposal identifiers, preserving request order in provenance.
[[nodiscard]] KnowledgeTransactionDraft approval_draft(std::string gate,
                                                       std::vector<std::string> ids,
                                                       const std::string& snapshot,
                                                       const std::string& revision,
                                                       const OptionalNullable<std::string>& review);
// Check the previous content before replacing any document.
[[nodiscard]] KnowledgeStatus check_okf_writes(const std::vector<SemanticOkfWrite>& files,
                                               std::string_view name);
enum class WriteMode { Replace, Exclusive };
// Protect OKF and log writes with the same rollback guard.
[[nodiscard]] KnowledgeResult<KnowledgeTransaction> write_approved(
    const std::vector<SemanticOkfWrite>& files, const std::string& log,
    const KnowledgeTransactionDraft& draft, const std::optional<std::string>& expected,
    WriteMode mode = WriteMode::Replace);
// Encode assignment signals in the key order of the Node proposals.
[[nodiscard]] Json evidence_json(const std::vector<DomainAssignmentCandidate::Evidence>& evidence);
// A failed projection rebuild leaves the authoritative commit intact.
[[nodiscard]] bool projection_stale(const std::function<KnowledgeStatus()>& rebuild) noexcept;
// Run residual analysis after releasing the repository lock.
[[nodiscard]] KnowledgeResult<GateBResult> complete_edit(
    KnowledgeTransaction transaction, const std::function<KnowledgeStatus()>& rebuild,
    const std::function<KnowledgeResult<Json>()>& analyze);
} // namespace anatomia::knowledge::detail
