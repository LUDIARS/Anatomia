#pragma once

#include "cache/transcript.hpp"
#include "domains/authoring/suggest.hpp"
#include "domains/core/error.hpp"
#include "providers/index.hpp"

#include <functional>

namespace anatomia::project::detail {

// The transcript and fallback session of this process. ANATOMIA_CACHE_LOG enables it.
[[nodiscard]] const cache::ResolvedTranscript& measurement();
// The configured providers of a server, which record the token usage of every model call.
[[nodiscard]] providers::ProviderResult<providers::Providers> measured_providers();
// The model as the completion callback of the domain layer.
[[nodiscard]] std::function<Expected<std::string, domains::DomainDiagnostic>(std::string_view)>
completion(providers::LLMClient llm);
// The configured model and result cache for domain drafts. Commands do not measure the model.
[[nodiscard]] domains::AuthoringResult<domains::DraftModel> draft_model(bool measured);

} // namespace anatomia::project::detail
