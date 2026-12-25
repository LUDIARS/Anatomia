#include "domains/focused_testing/focused_testing.hpp"

#include "common/js/node_path.hpp"
#include "common/js/text.hpp"
#include "domains/focused_testing/inputs.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <iterator>
#include <utility>

namespace anatomia::domains::focused_testing {
namespace {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif
using Kind = FocusedVariableFact::Kind;
using Functions = std::vector<const FunctionNode*>;
using Fields = lapilli::OrderedMap<std::string, std::vector<FieldInfo>>;

std::string lower(std::string_view value) {
    auto lowered = js::to_lower(value);
    return lowered ? std::move(*lowered) : std::string(value);
}

// Type declarations can be split across multiple analyzed files.
Fields fields_by_type(const detail::InputsView& ctx) {
    Fields types;
    for (const auto& file : ctx.files) {
        if (!file.types) continue;
        for (const auto& type : *file.types) {
            if (!type.fields) continue;
            if (auto* existing = types.get(type.name)) {
                existing->insert(existing->end(), type.fields->begin(), type.fields->end());
            } else
                types.set(type.name, *type.fields);
        }
    }
    return types;
}

using Matches = lapilli::OrderedMap<std::pair<Kind, std::string>, FocusedVariableFact>;

// Keep the first declaration on equal priority and keep fields distinct from parameters.
template <typename Candidate>
void consider(Matches& matches, const Candidate& candidate, Kind kind,
              std::span<const VariableFocusPolicy> policies) {
    const auto name = lower(candidate.name);
    const auto key = std::pair{kind, candidate.name};
    for (const auto& policy : policies) {
        if (name.find(lower(policy.pattern)) == std::string::npos) continue;
        const auto* prior = matches.get(key);
        if (!prior || prior->priority > policy.priority) {
            matches.set(key, {candidate.name, kind, policy.priority, candidate.type});
        }
    }
}

// Sort by JavaScript code units, then by the text of the kind.
std::vector<FocusedVariableFact> variables(const FunctionNode& fn, const Fields& fields,
                                           std::span<const VariableFocusPolicy> policies) {
    Matches matches;
    if (fn.params) {
        for (const auto& param : *fn.params) consider(matches, param, Kind::Parameter, policies);
    }
    if (fn.enclosing_type) {
        if (const auto* members = fields.get(*fn.enclosing_type)) {
            for (const auto& member : *members) consider(matches, member, Kind::Field, policies);
        }
    }
    std::vector<FocusedVariableFact> result;
    for (auto& entry : matches) result.push_back(std::move(entry.second));
    std::ranges::sort(result, [](const auto& a, const auto& b) {
        const int cmp = lapilli::text::js_compare(a.name, b.name);
        return cmp ? cmp < 0 : a.kind == Kind::Field && b.kind == Kind::Parameter;
    });
    return result;
}

bool native_source(std::string_view file) {
    const auto dot = file.rfind('.');
    if (dot == file.npos) return false;
    const auto ext = lower(file.substr(dot));
    return ext == ".cpp" || ext == ".cc" || ext == ".cxx" || ext == ".h" || ext == ".hpp";
}

bool starts_with_any(std::string_view word, std::span<const std::string_view> prefixes) {
    for (const auto prefix : prefixes) {
        if (word.starts_with(prefix)) return true;
    }
    return false;
}

// JS \w without the Unicode flag uses only ASCII letters, digits and underscore.
constexpr std::string_view kWord = "abcdefghijklmnopqrstuvwxyz0123456789_";
constexpr std::string_view kMemory[] = {"new",  "delete",  "malloc", "free",  "buffer",
                                        "span", "pointer", "index",  "count", "size"};
constexpr std::string_view kAuthorization[] = {"auth",     "permission", "owner",  "token",
                                               "validate", "verify",     "server", "command",
                                               "action",   "input",      "player"};
constexpr std::string_view kTransition[] = {"state",  "status", "phase", "transition", "apply",
                                            "reduce", "health", "score", "inventory",  "progress"};
constexpr std::string_view kConcurrency[] = {"async", "await", "promise", "task",   "thread",
                                             "mutex", "lock",  "atomic",  "concurr"};
// Combine function evidence in source order, with a word boundary between records.
std::string function_text(const Functions& functions) {
    std::string text;
    for (const auto* fn : functions) {
        text += fn->name + " " + fn->signature + " ";
        if (fn->params) {
            for (const auto& param : *fn->params)
                text += param.name + " " + param.type.value_or("") + " ";
        }
        if (fn->body_ast) text += fn->body_ast->text;
        text += ' ';
    }
    return lower(text);
}

// Preserve the fixed risk order irrespective of which evidence appeared first.
std::vector<FocusRisk> infer_risks(const Functions& functions, FocusPriority priority) {
    const auto text = function_text(functions);
    bool memory =
        priority == FocusPriority::Critical && std::ranges::any_of(functions, [](const auto* fn) {
            return native_source(fn->source_range.file_path);
        });
    memory |= text.find_first_of("*&") != text.npos;
    bool authorization = false;
    bool transition = false;
    bool concurrency = false;
    std::string_view rest(text);
    while (!rest.empty()) {
        const auto start = rest.find_first_of(kWord);
        if (start == rest.npos) break;
        rest.remove_prefix(start);
        const auto word = rest.substr(0, rest.find_first_not_of(kWord));
        memory |= std::ranges::find(kMemory, word) != std::end(kMemory);
        authorization |= starts_with_any(word, kAuthorization);
        transition |= starts_with_any(word, kTransition);
        concurrency |= starts_with_any(word, kConcurrency);
        rest.remove_prefix(word.size());
    }
    std::vector<FocusRisk> risks{FocusRisk::Boundary};
    if (memory) risks.push_back(FocusRisk::MemorySafety);
    if (authorization) risks.push_back(FocusRisk::Authorization);
    if (transition) risks.push_back(FocusRisk::StateTransition);
    if (concurrency) risks.push_back(FocusRisk::Concurrency);
    risks.push_back(FocusRisk::Contract);
    return risks;
}

FocusedTargetFact make_target(const FunctionNode& fn, std::string_view root, const Fields& fields,
                              std::span<const VariableFocusPolicy> policies) {
    auto relative = path::relative(root, fn.source_range.file_path);
    auto file = relative ? std::move(*relative) : fn.source_range.file_path;
    std::ranges::replace(file, '\\', '/');
    return {fn.name, std::move(file), fn.source_range.start.line, variables(fn, fields, policies)};
}

bool target_less(const FocusedTargetFact& left, const FocusedTargetFact& right) {
    const int cmp = lapilli::text::js_compare(left.file, right.file);
    if (cmp) return cmp < 0;
    if (left.line != right.line) return right.line > left.line;
    return lapilli::text::js_compare(left.symbol, right.symbol) < 0;
}

using ById = lapilli::OrderedMap<std::string, const FunctionNode*>;

// Missing function records are ignored only if at least one implementor survives.
Expected<Functions, FocusedTestingDiagnostic> implementors(const detail::InputsView& ctx,
                                                           const ById& functions,
                                                           const std::string& domain) {
    const auto detection = std::ranges::find(ctx.domains, domain, &DetectionResult::domain);
    const auto label = "focusedTesting domain \"" + domain + "\"";
    if (detection == ctx.domains.end()) {
        return Unexpected(FocusedTestingDiagnostic{FocusedTestingError::DomainNotFound,
                                                   label + " was not found in Anatomia analysis"});
    }
    Functions owners;
    for (const auto& id : detection->implementors) {
        const auto* fn = functions.get(id.value);
        if (fn) owners.push_back(*fn);
    }
    if (owners.empty()) {
        return Unexpected(FocusedTestingDiagnostic{FocusedTestingError::NoImplementors,
                                                   label + " has no analyzed implementors"});
    }
    return owners;
}

bool missing_variables(const FocusedDomainFact& fact) {
    return std::ranges::all_of(fact.targets,
                               [](const auto& target) { return target.variables.empty(); });
}

} // namespace

std::string_view to_string(FocusedTestingError code) noexcept {
    switch (code) {
        case FocusedTestingError::DomainNotFound: return "domain not found";
        case FocusedTestingError::NoImplementors: return "no implementors";
        case FocusedTestingError::NoVariableMatches: return "no variable matches";
    }
    return "unknown focused testing error";
}

// Resolve each policy in input order. Report the first unsatisfied policy to the caller.
Expected<FocusedTestingFacts, FocusedTestingDiagnostic> detail::evaluate(
    const InputsView& ctx, std::span<const DomainFocusPolicy> policies) {
    ById functions;
    for (const auto& fn : ctx.functions) {
        if (fn.id) functions.set(fn.id->value, &fn);
    }
    const auto fields = fields_by_type(ctx);
    FocusedTestingFacts result;
    for (const auto& policy : policies) {
        const auto owners = implementors(ctx, functions, policy.domain);
        if (!owners) return Unexpected(owners.error());
        auto& fact = result.domains.emplace_back();
        fact.domain = policy.domain;
        fact.priority = policy.priority;
        fact.risks = policy.risks;
        fact.rationale = policy.rationale;
        for (const auto* fn : *owners)
            fact.targets.push_back(make_target(*fn, ctx.repo_path, fields, policy.variables));
        std::ranges::stable_sort(fact.targets, target_less);
        if (!policy.variables.empty() && missing_variables(fact)) {
            return Unexpected(FocusedTestingDiagnostic{
                FocusedTestingError::NoVariableMatches,
                "focusedTesting variable patterns for domain \"" + policy.domain + "\"" +
                    " matched no analyzed parameters or fields"});
        }
        if (fact.risks.empty()) {
            fact.risks = infer_risks(*owners, policy.priority);
            fact.inferred_risks = fact.risks;
        }
    }
    return result;
}

} // namespace anatomia::domains::focused_testing
