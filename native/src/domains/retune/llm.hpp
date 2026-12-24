// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "domains/retune/error.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {
struct DomainDiagnostic;
} // namespace anatomia::domains

namespace anatomia::domains::retune {

// Same callback type as domains/core/card.hpp. The caller supplies the completion.
using LLMClient = std::function<Expected<std::string, DomainDiagnostic>(std::string_view prompt)>;

// Remove an optional Markdown fence around a completion.
[[nodiscard]] std::string strip_fence(std::string_view text);
// Isolate the first balanced object or array while respecting quoted strings.
[[nodiscard]] std::string extract_json(std::string_view text);
// Decode the injected completion and retain the Node diagnostic on invalid JSON.
[[nodiscard]] Expected<Json, RetuneDiagnostic> call_llm_json(const LLMClient& llm,
                                                             std::string_view prompt) noexcept;
// Treat null as an empty sequence and a single object as a one-element sequence.
[[nodiscard]] std::vector<Json> as_array(const Json& value);

} // namespace anatomia::domains::retune
