// Domain: static-anatomy
#pragma once

#include "dag/parser.hpp"

#include <unordered_map>

namespace anatomia::dag::detail {

using NodeMetadata = std::unordered_map<const AstNode*, Tree::NodeInfo>;

// Derive named children, field lookups and sibling links from one complete positional list.
void index_children(AstNode& parent, NodeMetadata& metadata);

} // namespace anatomia::dag::detail
