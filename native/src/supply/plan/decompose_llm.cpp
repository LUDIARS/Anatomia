#include "supply/plan/decompose_llm.hpp"

#include "providers/claude_cli_llm.hpp"
#include "supply/plan/detail.hpp"

#include <lapilli/one_shot.hpp>
#include <lapilli/process.hpp>
#include <lapilli/text.hpp>

namespace anatomia::supply {
namespace {
using lapilli::Json;
using Strings = std::vector<std::string>;

constexpr std::string_view kSystemPrompt =
    "You split a software task into DOMAIN-SIZED pieces for a code-architecture tool. "
    "You are given the task text and the domains the repositories declare (name, description, "
    "owned path patterns). "
    "Answer with ONE JSON object and nothing else. Do not add prose or a code fence. "
    "Never invent a repo id or a domain name that is not in the candidate list, except inside "
    "newDomain. "
    "Keep responsibility text in the same language as the task.";

constexpr std::string_view kAnswerShape =
    R"({"items":[{"id":"<short stable id for this piece, e.g. 1>",)"
    R"("dependsOn":["<id of another item this piece calls into>"],)"
    R"("repo":"<repo id from the list>","domain":"<domain name>","status":"existing | new",)"
    R"("responsibility":"<what this piece is responsible for>",)"
    R"("plannedPaths":["<repo-relative path this piece will touch>"],)"
    R"("neededTypes":["<type or data definition this piece needs>"],)"
    R"("newDomain":{"name":"<only when status is new>",)"
    R"("description":"<one line, reviewed by a human later>",)"
    R"("membership":[{"pathPattern":"(^|/)src/<dir>/[^/]+$"}]}}],)"
    R"("unresolved":[{"repo":"<repo id>","subject":"<responsibility>",)"
    R"("reason":"<why no domain fits>"}],"questions":["<question for the human>"]})";

const Json* field(const Json& row, const char* key) {
    const auto found = row.is_object() ? row.find(key) : row.end();
    return row.is_object() && found != row.end() ? &*found : nullptr;
}
std::string text(const Json& row, const char* key) {
    const auto* value = field(row, key);
    return value && value->is_string() ? value->get<std::string>() : std::string{};
}
Strings strings(const Json* value) {
    Strings out;
    if (value && value->is_array())
        for (const auto& item : *value)
            if (item.is_string() && !lapilli::text::js_trim(item.get<std::string>()).empty())
                out.push_back(item.get<std::string>());
    return out;
}

// The first "{...}" block of a possibly fenced answer.
Json parse_object(std::string_view answer) {
    const auto head = [&] {
        constexpr long long kShown = 200;
        return lapilli::text::js_slice(answer, 0, kShown);
    };
    const auto start = answer.find('{');
    const auto end = answer.rfind('}');
    if (start == answer.npos || end == answer.npos || end <= start)
        throw std::runtime_error("LLM decomposition answer has no JSON object: " + head());
    auto parsed = map::detail::parse_json(answer.substr(start, end - start + 1));
    if (!parsed) throw std::runtime_error("LLM decomposition answer is not valid JSON: " + head());
    return std::move(*parsed);
}

std::vector<PlanUnresolved> read_unresolved(const Json* value) {
    std::vector<PlanUnresolved> out;
    if (!value || !value->is_array()) return out;
    for (const auto& row : *value) {
        auto subject = text(row, "subject");
        if (subject.empty()) continue;
        const auto* reason = field(row, "reason");
        out.push_back(
            {text(row, "repo"), std::move(subject),
             reason && reason->is_string() ? reason->get<std::string>() : "理由の記載なし"});
    }
    return out;
}

// A new item without a usable declaration still plans. Its membership may be empty.
PlanNewDomain read_new_domain(const Json* value, const std::string& domain) {
    PlanNewDomain out;
    out.name = domain;
    if (!value) return out;
    if (auto name = text(*value, "name"); !name.empty()) out.name = std::move(name);
    out.description = text(*value, "description");
    const auto* membership = field(*value, "membership");
    if (membership && membership->is_array())
        for (const auto& row : *membership)
            if (auto pattern = text(row, "pathPattern"); !pattern.empty())
                out.membership.push_back({std::move(pattern)});
    return out;
}

bool declares(std::span<const PlanDomainCandidate> candidates, std::string_view repo,
              std::string_view domain) {
    return std::ranges::any_of(candidates, [&](const PlanDomainCandidate& candidate) {
        return candidate.repo == repo && candidate.name == domain;
    });
}

// Append one piece, or the reason why the plan cannot use it. A domain outside the candidate
// list would send the author to a declaration that does not exist.
void read_item(Decomposition& out, const Json& row,
               std::span<const PlanDomainCandidate> candidates) {
    DecomposedItem item;
    item.repo = text(row, "repo");
    item.domain = text(row, "domain");
    item.responsibility = text(row, "responsibility");
    if (item.repo.empty() || item.domain.empty()) return;
    const auto subject = item.responsibility.empty() ? item.domain : item.responsibility;
    if (!std::ranges::contains(candidates, item.repo, &PlanDomainCandidate::repo)) {
        out.unresolved.push_back(
            {item.repo, subject, "未知のリポジトリ \"" + item.repo + "\" を指しています"});
        return;
    }
    if (text(row, "status") == "new") {
        item.status = PlanStatus::New;
        item.new_domain = read_new_domain(field(row, "newDomain"), item.domain);
        const auto& description = item.new_domain->description;
        out.questions.push_back("[" + item.repo + "] 新規ドメイン \"" + item.domain +
                                "\" の定義は LLM の下書きです。説明・membership "
                                "を人間がレビューしてください (説明案: " +
                                (description.empty() ? "(なし)" : description) + ")。");
    } else if (!declares(candidates, item.repo, item.domain)) {
        out.unresolved.push_back(
            {item.repo, subject,
             "宣言されていないドメイン \"" + item.domain + "\" を既存として指しています"});
        return;
    }
    item.planned_paths = strings(field(row, "plannedPaths"));
    item.needed_types = strings(field(row, "neededTypes"));
    // Kept as the model wrote them. build_plan() maps them to the ids of the plan.
    item.depends_on = strings(field(row, "dependsOn"));
    if (auto id = text(row, "id"); !id.empty()) item.source_id = std::move(id);
    out.items.push_back(std::move(item));
}

Decomposition parse(std::string_view answer, std::span<const PlanDomainCandidate> candidates) {
    const auto parsed = parse_object(answer);
    Decomposition out;
    out.unresolved = read_unresolved(field(parsed, "unresolved"));
    out.questions = strings(field(parsed, "questions"));
    if (const auto* items = field(parsed, "items"); items && items->is_array())
        for (const auto& row : *items) read_item(out, row, candidates);
    if (out.items.empty() && out.unresolved.empty())
        throw std::runtime_error("LLM decomposition returned no usable items");
    return out;
}
} // namespace

const std::string& plan_model() {
    static const std::string model = lapilli::one_shot::resolve_model(
        "opus", lapilli::one_shot::Provider::claude, lapilli::process::current_environment());
    return model;
}

std::string build_decompose_prompt(std::string_view task,
                                   std::span<const PlanDomainCandidate> candidates) {
    std::string out = "TASK: " + std::string{task} +
                      "\n\nCANDIDATE DOMAINS (repo / domain / implementors / description / owned "
                      "paths):";
    for (const auto& candidate : candidates) {
        const auto paths = lapilli::text::js_join(candidate.path_patterns, ", ");
        out += "\n- " + candidate.repo + " / " + candidate.name + " / " +
               std::to_string(candidate.implementors) +
               " impl\n    description: " + candidate.description +
               "\n    paths: " + (paths.empty() ? "(none declared)" : paths);
    }
    out += "\n\nAnswer with this JSON shape:\n";
    out += kAnswerShape;
    out +=
        "\nOmit newDomain for existing domains. Use empty arrays when there is nothing to "
        "report.\ndependsOn states the direction of the work: list the ids this piece calls "
        "INTO, never the callers.";
    return out;
}

SupplyResult<Decomposition> decompose_with_llm(std::string_view task,
                                               std::span<const PlanDomainCandidate> candidates,
                                               const LlmDecomposeOptions& options) {
    return plan_detail::checked(SupplyError::Provider, [&] {
        const auto client =
            options.llm ? options.llm
                        : plan_detail::require(providers::create_claude_cli_llm(
                              {.model = options.model ? *options.model : plan_model(),
                               .bin = options.bin,
                               .system_prompt = std::string{kSystemPrompt},
                               .timeout_ms = options.timeout_ms.value_or(kPlanLlmTimeoutMs)}));
        return parse(plan_detail::require(client(build_decompose_prompt(task, candidates))),
                     candidates);
    });
}

SupplyResult<Decomposition> parse_decomposition(std::string_view answer,
                                                std::span<const PlanDomainCandidate> candidates) {
    return plan_detail::checked(SupplyError::Provider, [&] { return parse(answer, candidates); });
}
} // namespace anatomia::supply
