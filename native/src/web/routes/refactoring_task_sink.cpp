// @spec リファクタリング提案生成 + 調整タスク発行 (task sink)
#include "web/routes/refactoring_task_sink.hpp"

#include "common/external_wait.hpp"

#include <lapilli/http/client.hpp>
#include <lapilli/text.hpp>
#include <lapilli/url.hpp>

#include <chrono>
#include <utility>

namespace anatomia::web::detail {
namespace {
using knowledge::KnowledgeResult;
using knowledge::RefactoringTask;
using lapilli::Json;

constexpr std::size_t kMaxTaskId = 256;
constexpr std::chrono::seconds kTimeout{30};

Unexpected<knowledge::KnowledgeFailure> failure(std::string message) {
    return Unexpected{knowledge::KnowledgeFailure{
        knowledge::KnowledgeError::InvalidInput, std::move(message), {}}};
}

KnowledgeResult<RefactoringTask> decode_task(const Json& body) {
    const auto text = [&body](std::string_view key) {
        const bool present = body.is_object() && body.contains(key) && body.at(key).is_string();
        return present ? body.at(key).get<std::string>() : std::string{};
    };
    const auto id = lapilli::text::js_trim(text("id"));
    const auto status = text("status");
    if (id.empty() || lapilli::text::js_length(id) > kMaxTaskId ||
        (status != "open" && status != "done"))
        return failure("task sink returned invalid task");
    return RefactoringTask{id, status == "open" ? knowledge::RefactoringTaskStatus::Open
                                                : knowledge::RefactoringTaskStatus::Done};
}

KnowledgeResult<RefactoringTask> issue(const std::string& endpoint, const Json& proposal) {
    const auto& id = proposal.at("proposalId");
    lapilli::http::ClientRequest request;
    request.method = "POST";
    request.url = endpoint;
    request.headers = {{"accept", "*/*"},
                       {"content-type", "application/json"},
                       {"idempotency-key", id.get<std::string>()}};
    request.body = lapilli::json::stringify({{"proposalId", id}, {"proposal", proposal}});
    // A redirect could forward repository-derived proposal data to a host other than the
    // explicitly configured task service.
    request.redirect = lapilli::http::RedirectMode::error;
    request.timeout = kTimeout;
    request.user_agent = "anatomia";
    lapilli::http::FetchFailure failed;
    const auto response = [&] {
        const ExternalWait wait;
        return lapilli::http::try_fetch(request, &failed);
    }();
    if (!response) return failure(failed.message);
    if (!response->ok()) return failure("task sink failed: " + std::to_string(response->status));
    return decode_task(response->json());
}
} // namespace

knowledge::RefactoringTaskSink http_refactoring_task_sink(std::string endpoint) {
    return {[endpoint = std::move(endpoint)](const Json& proposal) {
        try {
            return issue(endpoint, proposal);
        } catch (const std::exception& error) {
            return KnowledgeResult<RefactoringTask>{failure(error.what())};
        }
    }};
}

KnowledgeResult<knowledge::RefactoringTaskSink> configured_refactoring_task_sink(
    const lapilli::process::EnvList& env) {
    using lapilli::process::env_get;
    using lapilli::text::js_trim;
    const auto kind = js_trim(env_get(env, "ANATOMIA_REFACTORING_TASK_SINK").value_or("memoria"));
    if (kind != "memoria" && kind != "cc")
        return failure("ANATOMIA_REFACTORING_TASK_SINK must be memoria or cc");
    const std::string variable = kind == "cc" ? "CONCORDIA_TASK_WORKFLOW_URL" : "MEMORIA_TASK_URL";
    const auto endpoint = js_trim(env_get(env, variable).value_or(""));
    if (endpoint.empty()) return failure(variable + " is required for refactoring task issuance");
    const auto url = lapilli::url::parse(endpoint);
    if (!url) return failure(variable + " must be an absolute HTTP(S) URL");
    if ((url->protocol != "http:" && url->protocol != "https:") || !url->username.empty() ||
        !url->password.empty() || !url->hash.empty())
        return failure(variable + " must be an HTTP(S) URL without credentials or a fragment");
    return http_refactoring_task_sink(url->href());
}
} // namespace anatomia::web::detail
