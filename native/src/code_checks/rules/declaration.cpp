// @spec C++ code-level static checks
#include "code_checks/rules/declaration.hpp"

#include "code_checks/evidence.hpp"
#include "code_checks/locals.hpp"
#include "code_checks/matching.hpp"

#include <set>
namespace anatomia::code_checks {
namespace {
using namespace query;
constexpr auto kCategory = CheckCategory::Declaration;

// Follow the operand through wrappers, stopping at the first operation on it.
bool may_write(const AstNode& use, const AstNode& function) {
    if (inside_nested_lambda(use, function)) return true;
    const auto* child = &use;
    auto* parent = use.parent;
    while (has_type(parent, {"subscript_expression", "field_expression", "parenthesized_expression",
                             "pointer_expression"})) {
        if (parent->type == "pointer_expression" && node_text(parent->child(0)) == "&") return true;
        if (parent->type == "field_expression" && has_type(parent->parent, {"call_expression"}))
            return true;
        child = parent;
        parent = parent->parent;
    }
    if (has_type(parent, {"assignment_expression"})) return optional_field(parent, "left") == child;
    if (has_type(parent, {"binary_expression"}))
        return node_text(optional_field(parent, "operator")) == ">>" &&
               optional_field(parent, "right") == child;
    return has_type(parent, {"update_expression", "argument_list", "for_range_loop"});
}
bool value_candidate(const LocalVariable& local) {
    return local.is_initialized && !local.is_const && !local.is_static && !local.is_reference &&
           !local.is_pointer && !local.is_array;
}
struct Scalar {
    js::Regex names = matching::compile_pattern(
        R"(^(?:(?:un)?signed\s+)?(?:bool|char|char8_t|char16_t|char32_t)"
        R"(|wchar_t|short|int|long|long\s+long|float|double|long\s+double|unsigned|signed)"
        R"(|(?:std::)?(?:size_t|ptrdiff_t|intptr_t|uintptr_t|u?int(?:8|16|32|64)_t))$)");
    js::Regex spaces = matching::compile_pattern(R"(\s+)", "g");
    bool matches_scalar(const std::string& text) {
        const auto replaced = matching::require_match_result(spaces.replace(text, " "));
        return matching::require_match_result(
            names.test(lapilli::text::js_trim(lapilli::text::to_utf8(replaced))));
    }
};
// Declarations share a statement identity but have separate use sites.
void inspect_bindings(std::vector<RawFinding>& out, const AstNode& fn, Scalar& types) {
    const auto locals = local_variables(fn);
    const auto symbol = function_name(fn);
    std::set<const AstNode*> reported;
    for (const auto& local : locals) {
        const auto uses = uses_of(local, locals);
        const bool scalar = types.matches_scalar(local.type_text);
        const auto name = "`" + local.name + "`";
        const auto add = [&](const std::string& rule, const std::string& message) {
            out.push_back(
                make_finding(kCategory, "declaration/" + rule, local.identifier, message, symbol));
        };
        if (!local.is_initialized && !local.is_static && (scalar || local.is_pointer) &&
            !local.is_array)
            add("uninitialized", name + " is declared without an initial value");
        if (local.siblings > 1 && reported.insert(&local.declaration.get()).second)
            add("multiple-per-statement",
                std::to_string(local.siblings) +
                    " variables in one declaration; declare one per statement");
        if (uses.empty() && scalar) add("unused", name + " is never used");
        if (value_candidate(local) && !uses.empty() &&
            std::ranges::none_of(uses, [&](const auto* use) { return may_write(*use, fn); }))
            add("const-candidate", name + " is never modified; declare it const");
    }
}
std::vector<RawFinding> check_declaration(const CheckedSource& source, const CodeCheckThresholds&) {
    std::vector<RawFinding> out;
    Scalar types;
    for (const auto* fn : function_definitions(source.root)) inspect_bindings(out, *fn, types);
    return out;
}
} // namespace
const CheckFamily declaration_family{
    .category = kCategory,
    .rules = {{"declaration/uninitialized", Severity::Warning},
              {"declaration/multiple-per-statement", Severity::Info},
              {"declaration/unused", Severity::Warning},
              {"declaration/const-candidate", Severity::Info}},
    .check = check_declaration};
} // namespace anatomia::code_checks
