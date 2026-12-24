// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/engine.hpp"
#include "domains/core/error.hpp"
#include "domains/core/matcher.hpp"

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {

// A positive template requires a match. A negative template forbids one.
struct TemplateRule {
    std::string id;
    std::string pattern;
    std::vector<std::string> metavars;
    Lang language = Lang::Cpp;
    bool positive = false;
    std::optional<std::string> description;
};

// The aliasing pointer keeps the detached tree storage alive after the parser is released.
struct PreparedTemplateMatcher {
    std::string key;
    std::shared_ptr<const AstNode> root;
};

// Turn metavariables and argument wildcards into parser-safe identifiers.
[[nodiscard]] std::string encode_pattern(std::string_view pattern);

// The key includes a NUL separator between language and pattern. Polarity is immaterial.
[[nodiscard]] std::string template_match_key(const TemplateRule& rule);

// Parse the active patterns once before walking the source files.
[[nodiscard]] Expected<std::vector<PreparedTemplateMatcher>, DomainDiagnostic>
prepare_template_matchers(std::span<const TemplateRule> templates) noexcept;

// Populate the caller's match records before it releases the function bodies.
void record_template_matches(std::span<const PreparedTemplateMatcher> templates,
                             std::span<FunctionNode> functions);

// Produce the predicate that refers to this template by id.
[[nodiscard]] Predicate compile_template(const TemplateRule& rule);

// Match a live body or consult its detached match record.
[[nodiscard]] Expected<std::optional<MatchResult>, DomainDiagnostic> match_template(
    const TemplateRule& rule, const FunctionNode& function);

// Apply polarity to each result. A missing rule_id uses the template's own id.
[[nodiscard]] Expected<std::vector<Violation>, DomainDiagnostic> evaluate_template(
    const TemplateRule& rule, std::span<const FunctionNode> functions,
    std::optional<std::string_view> rule_id = std::nullopt);

// Synchronous resolver. The caller keeps both input collections alive until it is discarded.
[[nodiscard]] TemplateResolver make_template_resolver(std::span<const TemplateRule> templates
                                                      [[clang::lifetimebound]],
                                                      std::span<const FunctionNode> functions
                                                      [[clang::lifetimebound]]);

} // namespace anatomia::domains
