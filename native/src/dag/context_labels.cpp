// Domain: static-anatomy
#include "context_labels.hpp"

#include "ast_utils.hpp"

#include <algorithm>

namespace anatomia::dag {
namespace {
using detail::collapse;
using detail::field;
using detail::is;

std::string condition(const AstNode& directive) {
    std::string text;
    for (const auto* child : directive.named_children) {
        if (child) text.append(" ").append(child->text);
    }
    return collapse(text);
}
std::string branch_label(const AstNode& node) {
    if (node.type == "elif_directive") return "elif:" + condition(node);
    if (node.type == "else_directive") return "else";
    return {};
}
// Move past complete nested conditions without exposing their elif and else branches.
bool skip_nested(const AstNode& sibling, std::size_t& depth) {
    if (sibling.type == "endif_directive") {
        ++depth;
        return true;
    }
    if (depth == 0) return false;
    if (sibling.type == "if_directive") --depth;
    return true;
}
} // namespace

// String siblings and simple arrays distinguish registrations with the same callback body.
std::vector<std::string> argument_labels(std::span<const AstNode* const> args, std::size_t slot) {
    std::vector<std::string> labels;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (i == slot || !args[i]) continue;
        const auto& arg = *args[i];
        if (arg.type == "string") labels.push_back(arg.text);
        if (arg.type != "array") continue;
        if (!std::ranges::all_of(arg.named_children, [](const auto* item) {
                return is(item, {"string", "identifier", "member_expression", "this"});
            }))
            continue;
        std::vector<std::string> elements;
        for (const auto* child : arg.named_children)
            elements.push_back(collapse(child->text, true));
        labels.push_back("[" + lapilli::text::js_join(elements, ",") + "]");
    }
    return labels;
}

std::optional<std::string> nested_preprocessor_label(const AstNode& node) {
    if (node.type == "preproc_else") return "preproc:else";
    if (!is(&node, {"preproc_if", "preproc_ifdef", "preproc_elif", "preproc_elifdef"}))
        return std::nullopt;
    const auto* test = field(&node, "condition");
    if (!test) test = field(&node, "name");
    return "preproc:" + node.type.substr(std::string_view{"preproc_"}.size()) + ":" +
           (test ? collapse(test->text) : "");
}

// C# branches are siblings. A completed conditional hides its inner directives.
std::optional<std::string> flat_directive_label(const AstNode& node) {
    if (!node.parent) return std::nullopt;
    const auto& siblings = node.parent->named_children;
    std::size_t depth = 0;
    std::string branch;
    auto it = std::ranges::find(siblings, &node);
    if (it == siblings.end()) return std::nullopt;
    while (it != siblings.begin()) {
        const auto* sibling = *--it;
        if (!sibling || skip_nested(*sibling, depth)) continue;
        if (sibling->type == "if_directive")
            return "preproc:" + (branch.empty() ? "if" : branch) + ":" + condition(*sibling);
        if (branch.empty()) branch = branch_label(*sibling);
    }
    return std::nullopt;
}

} // namespace anatomia::dag
