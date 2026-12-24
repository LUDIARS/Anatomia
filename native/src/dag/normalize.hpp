// Domain: static-anatomy
#pragma once

#include "common/types.hpp"

#include <string>

namespace anatomia::dag {

// Both functions use the body and its parent chain, including the parameter bindings.
[[nodiscard]] std::string normalize(const AstNode& node);
// Encode the owning declaration and scope with parameter bindings renamed.
[[nodiscard]] std::string normalize_signature_shape(const AstNode& body_node);

} // namespace anatomia::dag
