// Domain: static-anatomy
#pragma once

#include "common/types.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::dag {

// Use the factory call spelling to distinguish its result from a declared class.
[[nodiscard]] std::string factory_type_name(std::string_view factory_name);
// Collect unique extends and implements targets in declaration order.
[[nodiscard]] std::vector<std::string> script_bases(const AstNode& container);
// Extract an identifier parameter and any annotation useful for receiver resolution.
[[nodiscard]] std::optional<ParamInfo> script_param(const AstNode& param);
// Keep unambiguous class members inferred from declarations and assignments to this.
[[nodiscard]] std::vector<FieldInfo> script_fields(const AstNode& container);
// Identify a named factory that returns an object literal directly.
[[nodiscard]] std::optional<std::string> factory_return_type(const AstNode& fn);
// Find the factory owning a method in its returned object.
[[nodiscard]] std::optional<std::string> factory_method_owner(const AstNode& method);
// Distinguish getter and setter declarations from ordinary methods.
[[nodiscard]] std::optional<FunctionNode::Accessor> accessor_kind(const AstNode& node);

} // namespace anatomia::dag
