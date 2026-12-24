// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "knowledge/error.hpp"

#include <string>

namespace anatomia::knowledge {

// Canonical UTF-8 bytes for integrity hashes. Sort object keys recursively by UTF-16 code unit.
[[nodiscard]] KnowledgeResult<std::string> canonical_json(const Json& value);

} // namespace anatomia::knowledge
