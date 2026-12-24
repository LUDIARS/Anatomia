// Domain: static-anatomy
#pragma once

#include "common/types.hpp"
#include "dag/parser.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::dag {

// Follow nested C++ declarators to the declared symbol.
[[nodiscard]] std::optional<std::string> find_declarator_name(const AstNode& node);
// Resolve the unqualified class name if the type can identify a receiver.
[[nodiscard]] std::optional<std::string> simple_type_name(const AstNode* type_node);
// Read the first template or generic argument as an element type when available.
[[nodiscard]] std::optional<std::string> template_element_name(const AstNode* type_node);

// Collect class, struct and interface metadata in source order.
[[nodiscard]] std::vector<TypeDecl> extract_type_decls(const Tree& tree,
                                                       std::string_view file_path = "<memory>");

// The tree supplies all source slices. Each returned function owns a detached body and
// starts with no AnchorId. Keep the tree for any subsequent file-wide reference analysis.
[[nodiscard]] std::vector<FunctionNode> extract_functions(const Tree& tree,
                                                          std::string_view file_path = "<memory>");

} // namespace anatomia::dag
