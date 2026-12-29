// @spec C++ code-level static checks
#include "code_checks/rules/obfuscation.hpp"

#include "code_checks/evidence.hpp"

#include <lapilli/text.hpp>

#include <map>
namespace anatomia::code_checks {
namespace {
using namespace query;
constexpr auto kCategory = CheckCategory::Obfuscation;

RawFinding style_issue(const AstNode& node, const std::string& rule, std::string message) {
    return make_finding(kCategory, "obfuscation/" + rule, node, std::move(message),
                        symbol_at(node));
}
void check_name(std::vector<RawFinding>& out, const AstNode* id,
                const CodeCheckThresholds& limits) {
    if (!id) return;
    const auto length = lapilli::text::js_length(id->text);
    const auto& allowed = limits.short_identifier_allow;
    if (static_cast<double>(length) > limits.short_identifier_max_length ||
        std::ranges::find(allowed, id->text) != allowed.end())
        return;
    out.push_back(
        with_measurement(style_issue(*id, "short-identifier",
                                     "`" + id->text + "` is too short to say what it holds"),
                         length, limits.short_identifier_max_length));
}
bool nested_ternary(const AstNode& node) {
    if (has_type(node.parent, {"conditional_expression"})) return false;
    return std::ranges::any_of(node.named_children, [](const auto* child) {
        return has_type(child, {"conditional_expression"}) ||
               (has_type(child, {"parenthesized_expression"}) &&
                has_type(first_named(child), {"conditional_expression"}));
    });
}
void inspect_names(std::vector<RawFinding>& out, const AstNode& node,
                   const CodeCheckThresholds& limits) {
    if (has_type(&node, {"declaration", "parameter_declaration", "optional_parameter_declaration",
                         "field_declaration"})) {
        for (const auto* declarator : node.children_for_field_name("declarator"))
            check_name(out, declared_identifier(declarator), limits);
    } else if (node.type == "function_definition")
        check_name(out, declared_identifier(node.child_for_field_name("declarator")), limits);
    else if (has_type(&node, {"class_specifier", "struct_specifier"}))
        check_name(out, node.child_for_field_name("name"), limits);
}
void check_lines(std::vector<RawFinding>& out, const CheckedSource& source, double limit) {
    for (std::size_t i = 0; i < source.lines.size(); ++i) {
        const auto length = lapilli::text::js_length(source.lines[i]);
        if (static_cast<double>(length) <= limit) continue;
        RawFinding raw;
        raw.category = kCategory;
        raw.rule = "obfuscation/long-line";
        raw.line = i + 1;
        raw.column = static_cast<std::size_t>(limit) + 1;
        raw.message = "line is " + std::to_string(length) + " characters long";
        out.push_back(with_measurement(std::move(raw), length, limit));
    }
}
void report_count(std::vector<RawFinding>& out, const SyntaxNodes& nodes, double limit,
                  const std::string& rule, const std::string& message) {
    if (static_cast<double>(nodes.size()) <= limit) return;
    const auto& first = *nodes.at(static_cast<std::size_t>(limit));
    out.push_back(with_measurement(style_issue(first, rule, std::to_string(nodes.size()) + message),
                                   nodes.size(), limit));
}
// Ignore for initializers and case terminators when counting statements.
std::vector<RawFinding> check_obfuscation(const CheckedSource& source,
                                          const CodeCheckThresholds& limits) {
    std::vector<RawFinding> out;
    std::map<std::size_t, SyntaxNodes> statements;
    SyntaxNodes macros;
    for (const auto* node : walk(source.root)) {
        inspect_names(out, *node, limits);
        if (node->type == "preproc_function_def") macros.push_back(node);
        if (node->type == "conditional_expression" && nested_ternary(*node))
            out.push_back(
                style_issue(*node, "nested-ternary",
                            "nested conditional operator; use if/else or a named helper"));
        if (node->type == "goto_statement")
            out.push_back(style_issue(*node, "goto", "`goto` makes control flow non-structured"));
        if (!has_type(node->parent, {"for_statement"}) &&
            has_type(node, {"expression_statement", "declaration", "return_statement",
                            "continue_statement", "goto_statement", "throw_statement"}))
            statements[node->start_position.row].push_back(node);
    }
    report_count(out, macros, limits.function_macros_per_file, "function-macro",
                 " function-like macros in one file; prefer inline functions or templates");
    for (const auto& row : statements)
        report_count(out, row.second, limits.statements_per_line, "dense-line",
                     " statements on one line");
    check_lines(out, source, limits.max_line_length);
    return out;
}
} // namespace
const CheckFamily obfuscation_family{.category = kCategory,
                                     .rules = {{"obfuscation/short-identifier", Severity::Warning},
                                               {"obfuscation/function-macro", Severity::Warning},
                                               {"obfuscation/nested-ternary", Severity::Warning},
                                               {"obfuscation/goto", Severity::Warning},
                                               {"obfuscation/dense-line", Severity::Warning},
                                               {"obfuscation/long-line", Severity::Info}},
                                     .check = check_obfuscation};
} // namespace anatomia::code_checks
