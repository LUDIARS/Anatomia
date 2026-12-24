// Domain: static-anatomy
#pragma once

#include "common/types.hpp"

#include <memory>

namespace anatomia::dag {

// Alias the body within a separately owned copy of the function and its shallow scope chain.
// Field lookups and positional children refer to the same nodes in the copy.
[[nodiscard]] std::shared_ptr<const AstNode> freeze_body(const AstNode& live_body);

} // namespace anatomia::dag
