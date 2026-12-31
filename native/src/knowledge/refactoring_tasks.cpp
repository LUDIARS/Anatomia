#include "knowledge/refactoring_tasks.hpp"

#include "knowledge/canonical_json.hpp"
#include "knowledge/log.hpp"
#include "knowledge/persistence.hpp"

#include <lapilli/crypto.hpp>

namespace anatomia::knowledge {
namespace {
using Task = RefactoringTask;
using Status = RefactoringTaskStatus;
std::optional<Task> previous_task(const KnowledgeGraph& graph, const std::string& id) {
    const auto* node = graph.nodes.get(id);
    if (!node || !node->data || !node->data->contains("task")) return {};
    const auto& task = node->data->at("task");
    if (!task.contains("id") || !task.at("id").is_string() || !task.contains("status")) return {};
    const auto& status = task.at("status");
    if (status != "open" && status != "done") return {};
    return Task{task.at("id").get<std::string>(), status == "open" ? Status::Open : Status::Done};
}
KnowledgeResult<KnowledgeTransactionDraft> task_draft(const Json& proposal, const Task& task,
                                                      const std::string& stamp) {
    const auto id = proposal.at("proposalId").get<std::string>();
    const Json data = {
        {"proposal", proposal},
        {"task", {{"id", task.id}, {"status", task.status == Status::Open ? "open" : "done"}}}};
    const auto bytes = canonical_json(data);
    if (!bytes) return Unexpected{bytes.error()};
    const auto key = canonical_json({{"proposalId", id}, {"task", data.at("task")}});
    if (!key) return Unexpected{key.error()};
    const auto revision = "sha256:" + stamp;
    KnowledgeTransactionDraft draft;
    draft.transaction_id = "tx:refactoring-task/" + lapilli::crypto::sha256_hex(*key);
    draft.analysis_snapshot_id = "analysis:" + stamp;
    draft.source_revisions = {{"code", revision}, {"spec", nullptr}, {"trace", nullptr}};
    draft.provenance.proposal_ids.push_back(id);
    draft.operations.emplace_back(UpsertNode{{id,
                                              KnowledgeNodeKind::RefactoringProposal,
                                              {},
                                              {revision, detail::sha256_digest(*bytes), {}, {}},
                                              data}});
    return draft;
}
} // namespace
RefactoringTaskService::RefactoringTaskService(KnowledgeProjectPort port, RefactoringTaskSink sink,
                                               DomainKnowledgeApplication domain)
    : port_(std::move(port)), sink_(std::move(sink)), domain_(std::move(domain)) {}
KnowledgeResult<RefactoringTaskService> RefactoringTaskService::create(KnowledgeProjectPort port,
                                                                       RefactoringTaskSink sink) {
    auto app = DomainKnowledgeApplication::create(port);
    if (!app) return Unexpected{app.error()};
    if (!sink.issue)
        return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                         "missing refactoring task sink");
    return RefactoringTaskService{std::move(port), std::move(sink), std::move(*app)};
}
KnowledgeResult<Task> RefactoringTaskService::issue(const Json& proposal) {
    const auto id = proposal.at("proposalId").get<std::string>();
    auto state = domain_.state();
    if (!state) return Unexpected{state.error()};
    if (const auto previous = previous_task(*state, id)) return *previous;
    const auto stamp = port_.fingerprint();
    if (!stamp) return Unexpected{stamp.error()};
    auto task = sink_.issue(proposal);
    if (!task) return Unexpected{task.error()};
    const auto draft = task_draft(proposal, *task, *stamp);
    if (!draft) return Unexpected{draft.error()};
    auto written = write_knowledge_transaction(domain_.knowledge_log_path(), *draft, state->head);
    if (!written && written.error().code == KnowledgeError::HeadConflict) {
        state = domain_.state();
        if (!state) return Unexpected{state.error()};
        if (const auto previous = previous_task(*state, id)) return *previous;
        written = write_knowledge_transaction(domain_.knowledge_log_path(), *draft, state->head);
    }
    if (!written) return Unexpected{written.error()};
    return task;
}
} // namespace anatomia::knowledge
