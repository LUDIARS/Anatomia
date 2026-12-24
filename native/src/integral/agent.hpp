// Domain: integral-search
#pragma once

#include "common/expected.hpp"
#include "integral/types.hpp"

#include <functional>
#include <string>
#include <string_view>

namespace anatomia::integral {

inline constexpr std::string_view kJudgePromptVersion = "2";
// The caller adapts the provider to report a judge failure at the search boundary.
using ScopeJudge = std::function<Expected<std::string, IntegralError>(std::string_view)>;

// Assemble the deterministic scope prompt from the query and search bundle.
[[nodiscard]] std::string assemble_judge_prompt(const IntegralQuery& query,
                                                const IntegralResult& result);
// Interpret a judge reply with the Node parser's coercions and defaults.
[[nodiscard]] Expected<ScopeDecision, IntegralError> parse_scope_decision(
    std::string_view text, const IntegralResult& result) noexcept;
// Ask the injected judge to narrow the search bundle.
[[nodiscard]] Expected<ScopeDecision, IntegralError> judge_scope(const IntegralQuery& query,
                                                                 const IntegralResult& result,
                                                                 const ScopeJudge& llm);

} // namespace anatomia::integral
