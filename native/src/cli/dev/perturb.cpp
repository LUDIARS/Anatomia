#include "cli/dev/perturb.hpp"

#include "cli/dev/sample.hpp"
#include "common/js/regex.hpp"
#include "dag/extract.hpp"
#include "dag/measure.hpp"
#include "dag/parser.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <functional>

namespace anatomia::cli::dev::perturb {
namespace {
namespace text = lapilli::text;

std::string replaced(std::string_view value, std::string_view pattern,
                     std::string_view replacement) {
    auto expression = unwrap(js::Regex::compile(pattern, "g"));
    return text::to_utf8(unwrap(expression.replace(value, replacement)));
}

// The name bound by the first init_declarator found from the end of the body.
std::string declared_local(const AstNode& body) {
    AstNode::Children pending{&body};
    while (!pending.empty()) {
        const auto* node = pending.back();
        pending.pop_back();
        if (node->type == "init_declarator") {
            const auto* name = node->child_for_field_name("declarator");
            if (name && name->type == "identifier") return name->text;
        }
        pending.insert(pending.end(), node->named_children.begin(), node->named_children.end());
    }
    return {};
}

bool is_plain_use(const AstNode& node) {
    const auto* parent = node.parent;
    if (!parent) return true;
    const bool field =
        parent->type == "field_expression" && parent->child_for_field_name("field") == &node;
    const bool callee =
        parent->type == "call_expression" && parent->child_for_field_name("function") == &node;
    return !field && !callee;
}

std::vector<std::size_t> plain_uses(const AstNode& body, const std::string& name) {
    std::vector<std::size_t> starts;
    AstNode::Children pending{&body};
    while (!pending.empty()) {
        const auto* node = pending.back();
        pending.pop_back();
        if (node->type == "identifier" && node->text == name && is_plain_use(*node))
            starts.push_back(node->start_index);
        pending.insert(pending.end(), node->named_children.begin(), node->named_children.end());
    }
    return starts;
}

// The brace that opens the body, past the parameter list and its qualifiers.
std::size_t body_open(const std::u16string& definition) {
    auto signature = unwrap(
        js::Regex::compile(R"(\)\s*(?:\bconst\b|\bnoexcept\b|\boverride\b|\bfinal\b|\s)*\s*\{)"));
    const auto found = unwrap(signature.exec(text::to_utf8(definition)));
    return definition.find(u'{', found ? found->index : 0);
}
} // namespace

std::optional<std::u16string> reformat(const std::u16string& definition) {
    auto value = replaced(text::to_utf8(definition), R"([ \t]+)", " ");
    value = replaced(value, R"(\n[ \t]*)", "\n  ");
    return text::to_utf16(replaced(value, R"(\n{2,})", "\n"));
}

std::optional<std::u16string> insert_comment(const std::u16string& definition) {
    const auto edited = dag::insert_body_comment(text::to_utf8(definition), Lang::Cpp);
    if (!edited || !*edited) return std::nullopt;
    return text::to_utf16(**edited);
}

std::optional<std::u16string> rename_local(const std::u16string& definition) {
    const auto tree = dag::parse(definition, Lang::Cpp);
    if (!tree) return std::nullopt;
    const auto functions = dag::extract_functions(*tree, "<p>");
    if (functions.empty() || !functions.front().body_ast) return std::nullopt;
    const auto& body = *functions.front().body_ast;
    const auto name = declared_local(body);
    if (name.empty()) return std::nullopt;
    auto starts = plain_uses(body, name);
    if (starts.empty()) return std::nullopt;
    std::ranges::sort(starts, std::greater{});
    const auto renamed = text::to_utf16(name + "_r");
    auto edited = definition;
    // The script cuts at endIndex, which a detached node does not have. Its slice(undefined) then
    // repeats the whole text after each renamed use. Keep that, since the counts depend on it.
    for (const auto start : starts) edited = edited.substr(0, start) + renamed + edited;
    return edited;
}

std::optional<std::u16string> add_statement(const std::u16string& definition) {
    const auto open = body_open(definition);
    if (open == definition.npos) return std::nullopt;
    auto edited = definition;
    edited.insert(open + 1, u"\n int __anatomia_probe = 0; (void)__anatomia_probe;\n");
    return edited;
}

bool has_wide_string(const std::u16string& definition) {
    auto wide = unwrap(js::Regex::compile(R"re("[^"\n]*  [^"\n]*")re"));
    return unwrap(wide.test(text::to_utf8(definition)));
}

} // namespace anatomia::cli::dev::perturb
