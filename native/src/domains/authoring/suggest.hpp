#pragma once

#include "domains/authoring/draft.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace anatomia::domains {

// The model to ask, its cache identity and the store that keeps its answers.
struct DraftModel {
    DraftCompletion complete;
    std::string id;
    std::shared_ptr<DraftCache> cache;
};

struct SuggestOptions {
    // Seed from spec headings instead of asking the configured model.
    bool no_llm = false;
    // Keep drafts with these names. An empty list keeps all of them.
    std::vector<std::string> only;
    // Resolve the model. It is called only when a model is needed.
    std::function<AuthoringResult<DraftModel>()> model;
};

// Read-only domain suggestions for the CLI and the MCP server.
[[nodiscard]] AuthoringResult<std::vector<DomainDraft>> suggest_domain_drafts(
    const DraftInputs& inputs, const SuggestOptions& options) noexcept;

} // namespace anatomia::domains
