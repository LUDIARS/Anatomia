// Domain: code-checks
#pragma once

#include "code_checks/syntax.hpp"
#include "common/types.hpp"

#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::code_checks {

// Syntax nodes are borrowed from the caller's tree for the lifetime of the local records.
struct LocalVariable {
    std::string name;
    std::reference_wrapper<const AstNode> identifier;
    std::reference_wrapper<const AstNode> declaration;
    std::reference_wrapper<const AstNode> scope;
    std::string type_text;
    bool is_static = false;
    bool is_const = false;
    bool is_reference = false;
    bool is_pointer = false;
    bool is_array = false;
    bool is_initialized = false;
    std::size_t siblings = 0;
};

// Borrow the innermost matching declaration from locals, or return null for a nonlocal.
[[nodiscard]] const LocalVariable* resolve_local(std::span<const LocalVariable> locals
                                                 [[clang::lifetimebound]],
                                                 const AstNode& use);

// Return uses of this exact binding, excluding shadowed names.
[[nodiscard]] SyntaxNodes uses_of(const LocalVariable& local,
                                  std::span<const LocalVariable> locals);

// Enumerate declarations in the function body, excluding nested lambdas.
[[nodiscard]] std::vector<LocalVariable> local_variables(const AstNode& function
                                                         [[clang::lifetimebound]]);

} // namespace anatomia::code_checks
