#pragma once

#include "common/types.hpp"
#include "domains/authoring/types.hpp"

#include <span>

namespace anatomia::domains {

// Drafts as synthesis returns them to the CLI, the MCP server and the prompt cache.
[[nodiscard]] Json encode(const DomainDraft& draft);
[[nodiscard]] Json encode(std::span<const DomainDraft> drafts);

} // namespace anatomia::domains
