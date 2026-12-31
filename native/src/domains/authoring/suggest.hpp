#pragma once

#include "domains/authoring/draft.hpp"

#include <string>
#include <vector>

namespace anatomia::domains {

struct SuggestOptions {
    // Seed from spec headings instead of asking the configured model.
    bool no_llm = false;
    // Keep drafts with these names. An empty list keeps all of them.
    std::vector<std::string> only;
};

// Read-only domain suggestions for the CLI and the MCP server.
[[nodiscard]] AuthoringResult<std::vector<DomainDraft>> suggest_domain_drafts(
    const DraftInputs& inputs, const SuggestOptions& options) noexcept;

} // namespace anatomia::domains
