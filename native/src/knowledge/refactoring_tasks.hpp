// Domain: domain-modeling
#pragma once

#include "knowledge/application/domain_application.hpp"

#include <functional>
#include <string>

namespace anatomia::review {
struct RefactoringProposal;
} // namespace anatomia::review

namespace anatomia::knowledge {

enum class RefactoringTaskStatus { Open, Done };

// Record the identity and current status returned by a task provider.
struct RefactoringTask {
    std::string id;
    RefactoringTaskStatus status = RefactoringTaskStatus::Open;
};

// Inject task issuance independently of the project's log persistence.
struct RefactoringTaskSink {
    std::function<KnowledgeResult<RefactoringTask>(const review::RefactoringProposal&)> issue;
};

// Use the proposal identity to recover a previously issued task from the log.
class RefactoringTaskService {
public:
    // Bind the task provider to a validated project knowledge application.
    [[nodiscard]] static KnowledgeResult<RefactoringTaskService> create(KnowledgeProjectPort port,
                                                                        RefactoringTaskSink sink);
    // Reuse an existing task and recheck for concurrent issuance on a head conflict.
    [[nodiscard]] KnowledgeResult<RefactoringTask> issue(
        const review::RefactoringProposal& proposal);

private:
    RefactoringTaskService(KnowledgeProjectPort port, RefactoringTaskSink sink,
                           DomainKnowledgeApplication domain);
    KnowledgeProjectPort port_;
    RefactoringTaskSink sink_;
    DomainKnowledgeApplication domain_;
};

} // namespace anatomia::knowledge
