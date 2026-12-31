#pragma once

#include "common/types.hpp"
#include "domains/authoring/types.hpp"

namespace anatomia::domains {

// The records Node stores and exports, with keys in the same order.
[[nodiscard]] Json to_json(const DomainDraft& draft);
// Includes the authored properties which the definition itself does not interpret.
[[nodiscard]] Json to_json(const EditableDomainDef& definition);

} // namespace anatomia::domains
