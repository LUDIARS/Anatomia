#include "knowledge/refactoring_tasks.hpp"

#include "knowledge/canonical_json.hpp"
#include "knowledge/log.hpp"
#include "knowledge/persistence.hpp"
#include "review/refactoring_proposals.hpp"

#include <lapilli/crypto.hpp>

#include <array>

namespace anatomia::knowledge {
namespace {
using Proposal = review::RefactoringProposal;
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
Json record(const Proposal& p) {
    constexpr auto kRules = std::to_array<std::string_view>(
        {"misfit", "low-cohesion", "layer-violation", "cycle", "structural-dup"});
    constexpr auto kActions = std::to_array<std::string_view>(
        {"move", "split-module", "break-cycle", "dedupe", "layer-fix"});
    auto targets = Json::array();
    for (const auto& item : p.targets)
        targets.push_back({{"stableId", item.stable_id}, {"file", item.file}, {"line", item.line}});
    const auto& e = p.evidence;
    const auto& r = p.impact_radius;
    Json result = {
        {"proposalId", p.proposal_id},
        {"rule", kRules.at(static_cast<std::size_t>(p.rule))},
        {"action", kActions.at(static_cast<std::size_t>(p.action))},
        {"targets", targets},
        {"evidence",
         {{"metric", e.metric},
          {"value", e.value},
          {"threshold", e.threshold},
          {"detail", e.detail}}},
        {"impactRadius",
         {{"codeSymbols", r.code_symbols}, {"modules", r.modules}, {"domains", r.domains}}}};
    if (p.task)
        result["task"] = {
            {"id", p.task->id},
            {"status", p.task->status == Proposal::Task::Status::Open ? "open" : "done"}};
    return result;
}
KnowledgeResult<KnowledgeTransactionDraft> task_draft(const Proposal& proposal, const Task& task,
                                                      const std::string& stamp) {
    const Json data = {
        {"proposal", record(proposal)},
        {"task", {{"id", task.id}, {"status", task.status == Status::Open ? "open" : "done"}}}};
    const auto bytes = canonical_json(data);
    if (!bytes) return Unexpected{bytes.error()};
    const auto key =
        canonical_json({{"proposalId", proposal.proposal_id}, {"task", data.at("task")}});
    if (!key) return Unexpected{key.error()};
    const auto revision = "sha256:" + stamp;
    KnowledgeTransactionDraft draft;
    draft.transaction_id = "tx:refactoring-task/" + lapilli::crypto::sha256_hex(*key);
    draft.analysis_snapshot_id = "analysis:" + stamp;
    draft.source_revisions = {{"code", revision}, {"spec", nullptr}, {"trace", nullptr}};
    draft.provenance.proposal_ids.push_back(proposal.proposal_id);
    draft.operations.emplace_back(UpsertNode{{proposal.proposal_id,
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
KnowledgeResult<Task> RefactoringTaskService::issue(const Proposal& proposal) {
    auto state = domain_.state();
    if (!state) return Unexpected{state.error()};
    if (const auto previous = previous_task(*state, proposal.proposal_id)) return *previous;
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
        if (const auto previous = previous_task(*state, proposal.proposal_id)) return *previous;
        written = write_knowledge_transaction(domain_.knowledge_log_path(), *draft, state->head);
    }
    if (!written) return Unexpected{written.error()};
    return task;
}
} // namespace anatomia::knowledge
