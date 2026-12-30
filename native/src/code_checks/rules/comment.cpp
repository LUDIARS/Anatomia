// @spec C++ code-level static checks
#include "code_checks/rules/comment.hpp"

#include "code_checks/cognitive_complexity.hpp"
#include "code_checks/evidence.hpp"
#include "code_checks/matching.hpp"
namespace anatomia::code_checks {
namespace {
using namespace query;
constexpr auto kCategory = CheckCategory::Comment;

// A template's documentation attaches to its outer declaration.
bool leading_comment(const AstNode& node) {
    const auto& target = has_type(node.parent, {"template_declaration"}) ? *node.parent : node;
    if (!target.parent) return false;
    const AstNode* previous = nullptr;
    for (const auto* sibling : target.parent->children) {
        if (sibling == &target) break;
        previous = sibling;
    }
    return has_type(previous, {"comment"}) &&
           previous->end_position.row + 1 >= target.start_position.row;
}
bool public_member(const AstNode& node) {
    bool accessible = has_type(node.parent->parent, {"struct_specifier"});
    for (const auto* sibling : node.parent->children) {
        if (sibling->start_index >= node.start_index) break;
        if (sibling->type == "access_specifier") accessible = sibling->text == "public";
    }
    return accessible;
}
const AstNode* public_declarator(const AstNode& node) {
    if (node.type == "function_definition") return function_declarator(node);
    if (!has_type(&node, {"declaration", "field_declaration"})) return nullptr;
    for (const auto* decl : node.children_for_field_name("declarator"))
        if (decl->type == "function_declarator") return decl;
    return nullptr;
}
void missing_doc(std::vector<RawFinding>& out, const AstNode& node, const std::string& name,
                 const std::string& kind) {
    if (name.empty() || leading_comment(node)) return;
    out.push_back(make_finding(
        kCategory, "comment/missing-doc", node,
        "public " + kind + " `" + name + "` has no comment saying what it is for", name));
}
// Handle type definitions separately from accessible free and member functions.
void inspect_surface(std::vector<RawFinding>& out, const AstNode& node) {
    if (has_type(&node, {"struct_specifier", "class_specifier"}) &&
        node.child_for_field_name("body")) {
        const auto* name = node.child_for_field_name("name");
        if (name && !has_type(node.parent, {"field_declaration"}))
            missing_doc(out, node, name->text, "type");
        return;
    }
    const auto* written = optional_field(public_declarator(node), "declarator");
    if (!written || written->text.starts_with('~') || written->text.starts_with("operator")) return;
    const bool member = has_type(node.parent, {"field_declaration_list"});
    if (member ? !public_member(node)
               : !has_type(node.parent, {"translation_unit", "declaration_list"}))
        return;
    if (std::ranges::any_of(node.children, [](const auto* child) {
            return has_type(child, {"default_method_clause", "delete_method_clause"});
        }))
        return;
    const auto* id = declared_identifier(written);
    missing_doc(out, node, id ? id->text : written->text, member ? "member function" : "function");
}
void complex_docs(std::vector<RawFinding>& out, const AstNode& root, double limit) {
    for (const auto* fn : function_definitions(root)) {
        const auto cost = cognitive_complexity(*fn);
        if (static_cast<double>(cost) < limit || leading_comment(*fn) ||
            !fn->descendants_of_type("comment").empty())
            continue;
        const auto message = "function of cognitive complexity " + std::to_string(cost) +
                             " has no comment explaining it";
        out.push_back(
            with_measurement(make_finding(kCategory, "comment/undocumented-complex",
                                          function_anchor(*fn), message, function_name(*fn)),
                             cost, limit));
    }
}
struct Patterns {
    js::Regex code = matching::compile_pattern(
        R"code((?:;\s*$|^\s*[{}]\s*$)code"
        R"code(|^\s*(?:if|for|while|switch|return|else)\b.*[;{)]\s*$|^\s*#\s*(?:include|define|if)\b))code");
    js::Regex example = matching::compile_pattern(
        R"((?:example|usage|e\.g\.|for instance|例|使い方|書式)|:\s*$)", "i");
    js::Regex doc = matching::compile_pattern(R"(^///|^/\*\*|^//!|@code|\\code)", "m");
    js::Regex wrapper = matching::compile_pattern(R"(^/\*+|\*+/$)", "g");
    js::Regex prefix = matching::compile_pattern(R"(^\s*(?://+|\*)\s?)");
};
// A leading example marker only excuses a block on a non-code line.
bool commented_code(const SyntaxNodes& block, Patterns& patterns) {
    using matching::require_match_result;
    std::size_t lines = 0;
    std::size_t code = 0;
    for (const auto* comment : block) {
        if (require_match_result(patterns.doc.test(comment->text))) return false;
        const auto body = lapilli::text::to_utf8(
            require_match_result(patterns.wrapper.replace(comment->text, "")));
        for (const auto raw : matching::split_lines(body)) {
            const auto line =
                lapilli::text::to_utf8(require_match_result(patterns.prefix.replace(raw, "")));
            if (lapilli::text::js_trim(line).empty()) continue;
            ++lines;
            if (require_match_result(patterns.code.test(line)))
                ++code;
            else if (require_match_result(patterns.example.test(line)))
                return false;
        }
    }
    return lines > 0 && code * 2 >= lines;
}
void comment_blocks(std::vector<RawFinding>& out, const AstNode& root) {
    Patterns patterns;
    SyntaxNodes block;
    const auto finish = [&] {
        if (commented_code(block, patterns))
            out.push_back(
                make_finding(kCategory, "comment/commented-out-code", *block.front(),
                             "commented-out code; delete it (version control keeps the history)"));
        block.clear();
    };
    for (const auto* node : root.descendants_of_type("comment")) {
        if (!block.empty() &&
            (block.back()->end_position.row + 1 != node->start_position.row ||
             !block.back()->text.starts_with("//") || !node->text.starts_with("//")))
            finish();
        block.push_back(node);
    }
    finish();
}
std::vector<RawFinding> check_comment(const CheckedSource& source,
                                      const CodeCheckThresholds& limits) {
    std::vector<RawFinding> out;
    if (source.is_header)
        for (const auto* node : walk(source.root)) inspect_surface(out, *node);
    complex_docs(out, source.root, limits.comment_required_complexity);
    comment_blocks(out, source.root);
    return out;
}
} // namespace
const CheckFamily comment_family{.category = kCategory,
                                 .rules = {{"comment/missing-doc", Severity::Warning},
                                           {"comment/undocumented-complex", Severity::Info},
                                           {"comment/commented-out-code", Severity::Info}},
                                 .check = check_comment};
} // namespace anatomia::code_checks
