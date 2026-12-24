// Domain: static-anatomy
#pragma once

#include "common/types.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::dag {

// Label callback siblings using string and dependency array arguments, excluding the slot.
[[nodiscard]] std::vector<std::string> argument_labels(std::span<const AstNode* const> args,
                                                       std::size_t slot);
// Identify the enclosing C++ conditional branch by its directive and condition.
[[nodiscard]] std::optional<std::string> nested_preprocessor_label(const AstNode& node);
// Recover the C# branch from earlier siblings, skipping completed nested directives.
[[nodiscard]] std::optional<std::string> flat_directive_label(const AstNode& node);

} // namespace anatomia::dag
