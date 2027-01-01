#pragma once

#include "common/types.hpp"
#include "domains/authoring/types.hpp"

#include <span>

namespace anatomia::domains {

// Drafts as synthesis returns them to the CLI, the MCP server and the prompt cache.
[[nodiscard]] Json encode(const DomainDraft& draft);
[[nodiscard]] Json encode(std::span<const DomainDraft> drafts);
// Includes the authored properties which the definition itself does not interpret.
[[nodiscard]] Json encode(const EditableDomainDef& definition);

} // namespace anatomia::domains
