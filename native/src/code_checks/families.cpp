// @spec C++ code-level static checks
#include "code_checks/families.hpp"

#include "code_checks/rules/comment.hpp"
#include "code_checks/rules/complexity.hpp"
#include "code_checks/rules/declaration.hpp"
#include "code_checks/rules/memory.hpp"
#include "code_checks/rules/obfuscation.hpp"
#include "code_checks/rules/placement.hpp"

namespace anatomia::code_checks {
const std::array<std::reference_wrapper<const CheckFamily>, 6> check_families{
    memory_family,      obfuscation_family, placement_family,
    declaration_family, complexity_family,  comment_family};
RuleSeverities default_severities() {
    RuleSeverities result;
    for (const CheckFamily& family : check_families)
        for (const auto& [rule, level] : family.rules) result.set(rule, level);
    return result;
}
} // namespace anatomia::code_checks
