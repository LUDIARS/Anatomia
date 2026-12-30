// @spec C++ code-level static checks
#include "code_checks/cognitive_complexity.hpp"

#include "code_checks/query.hpp"

namespace anatomia::code_checks {
namespace {
using namespace query;

enum class Logical { None, And, Or };
Logical logical_operator(const AstNode* node) {
    if (!has_type(node, {"binary_expression"})) return Logical::None;
    const auto op = node_text(optional_field(node, "operator"));
    if (op == "&&" || op == "and") return Logical::And;
    if (op == "||" || op == "or") return Logical::Or;
    return Logical::None;
}
// In-order traversal counts changes of operator without recursive calls.
std::size_t logical_increments(const AstNode& root) {
    std::size_t count = 0;
    auto previous = Logical::None;
    SyntaxNodes stack;
    const auto* node = &root;
    while (node || !stack.empty()) {
        while (logical_operator(node) != Logical::None) {
            stack.push_back(node);
            node = optional_field(node, "left");
        }
        if (stack.empty()) break;
        node = stack.back();
        stack.pop_back();
        const auto op = logical_operator(node);
        if (previous != op) ++count;
        previous = op;
        node = optional_field(node, "right");
    }
    return count;
}
struct Visit {
    const AstNode* node;
    std::size_t depth;
    bool else_if = false;
};
void push_children(std::vector<Visit>& stack, const AstNode& node, std::size_t depth) {
    for (const auto* child : node.named_children) stack.push_back({child, depth});
}
// Else-if continues the chain at the current level, a plain else adds one.
std::size_t visit_if(std::vector<Visit>& stack, Visit visit) {
    const auto depth = visit.depth;
    if (const auto* cond = optional_field(visit.node, "condition")) {
        stack.push_back({cond, depth});
    }
    if (const auto* arm = optional_field(visit.node, "consequence")) {
        stack.push_back({arm, depth + 1});
    }
    const auto* other = optional_field(visit.node, "alternative");
    auto cost = visit.else_if ? 1 : depth + 1;
    if (!other) return cost;
    const auto* inner = first_named(other);
    if (has_type(inner, {"if_statement"}))
        stack.push_back({inner, depth, true});
    else {
        ++cost;
        push_children(stack, *other, depth + 1);
    }
    return cost;
}
bool recursive_call(const AstNode& node, std::string_view name) {
    const auto callee = node_text(node.child_for_field_name("function"));
    const auto sep = name.rfind("::");
    return callee == name || (sep != std::string_view::npos && callee == name.substr(sep + 2));
}
std::size_t expression_cost(const AstNode* node, std::string_view name) {
    if (node->type == "goto_statement") return 1;
    if (logical_operator(node) != Logical::None && logical_operator(node->parent) == Logical::None)
        return logical_increments(*node);
    if (node->type == "call_expression" && recursive_call(*node, name)) return 1;
    return 0;
}
bool is_nested_structure(const AstNode* node) {
    return is_loop(node) || has_type(node, {"catch_clause", "conditional_expression"});
}
// An else-if chain and an ordinary nested statement have different depth rules.
std::size_t visit_statement(std::vector<Visit>& stack, Visit visit, std::string_view name) {
    const auto* node = visit.node;
    if (node->type == "if_statement") return visit_if(stack, visit);
    const bool nests = is_nested_structure(node) || node->type == "switch_statement";
    push_children(stack, *node,
                  visit.depth + (nests || node->type == "lambda_expression" ? 1U : 0U));
    return (nests ? visit.depth + 1 : 0) + expression_cost(node, name);
}
} // namespace

// An explicit stack keeps nesting independent of the native call stack.
std::size_t cognitive_complexity(const AstNode& function) {
    const auto* body = function.child_for_field_name("body");
    if (!body) return 0;
    const auto name = function_name(function);
    std::vector<Visit> stack{{body, 0}};
    std::size_t total = 0;
    while (!stack.empty()) {
        const auto visit = stack.back();
        stack.pop_back();
        total += visit_statement(stack, visit, name);
    }
    return total;
}
std::size_t cyclomatic_complexity(const AstNode& function) {
    std::size_t total = 1;
    const auto* body = function.child_for_field_name("body");
    if (!body) return total;
    for (const auto* node : walk(*body)) {
        if (is_nested_structure(node) || node->type == "if_statement" ||
            (node->type == "case_statement" && optional_field(node, "value")) ||
            logical_operator(node) != Logical::None)
            ++total;
    }
    return total;
}
} // namespace anatomia::code_checks
