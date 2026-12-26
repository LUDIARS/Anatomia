#include "domains/core/template.hpp"

#include "common/js/regex.hpp"
#include "dag/extract.hpp"

#include <lapilli/text.hpp>

#include <array>
#include <stdexcept>
namespace anatomia::domains {
namespace {
using Root = std::shared_ptr<const AstNode>;
std::string replace_all(std::string_view input, std::string_view pattern,
                        std::string_view replacement) {
    auto regex = js::Regex::compile(pattern, "g");
    if (!regex) throw std::runtime_error(regex.error().message);
    const auto result = regex->replace(input, replacement);
    if (!result) throw std::runtime_error(result.error().message);
    return lapilli::text::to_utf8(*result);
}
std::string serialize_bindings(const MatchResult& match) {
    std::vector<std::string> parts;
    for (const auto& [key, value] : match.bindings) parts.push_back(key + "=" + value);
    return lapilli::text::js_join(parts, ", ");
}
const std::optional<std::string>* stored_bindings(const FunctionNode& function,
                                                  const std::string& key) {
    return function.template_matches ? function.template_matches->get(key) : nullptr;
}
// Keep the detached body alive while selecting the first non-comment expression.
Root root_of(const Root& body) {
    for (const auto* child : body->named_children) {
        if (!child || child->type == "comment" || child->is_extra) continue;
        if (child->type == "expression_statement")
            for (const auto* inner : child->named_children)
                if (inner && !inner->is_extra) return Root(body, inner);
        return Root(body, child);
    }
    return body;
}
Expected<Root, DomainDiagnostic> parse_template_ast(const TemplateRule& rule) {
    try {
        auto statement = lapilli::text::js_trim_end(encode_pattern(rule.pattern));
        if (!statement.ends_with(';') && !statement.ends_with('}')) statement += ';';
        auto wrapper = "void __anatomia_tpl__() { " + statement + " }";
        if (rule.language == Lang::CSharp) wrapper = "class __A { " + wrapper + " }";
        const auto tree = dag::parse(lapilli::text::to_utf16(wrapper), rule.language);
        if (!tree)
            return Unexpected(DomainDiagnostic{DomainError::InvalidTemplate, tree.error().message});
        const auto functions = dag::extract_functions(*tree, "<template>");
        if (functions.empty() || !functions.front().body_ast)
            return Unexpected(
                DomainDiagnostic{DomainError::InvalidTemplate,
                                 "template wrapper did not yield an extractable function body"});
        return root_of(functions.front().body_ast);
    } catch (const std::exception& error) {
        return Unexpected(DomainDiagnostic{DomainError::InvalidTemplate, error.what()});
    }
}
} // namespace
std::string encode_pattern(std::string_view pattern) {
    return replace_all(replace_all(pattern, R"(\.\.\.)", "ANATOMIA_DOTS"),
                       R"(\$([A-Z_][A-Z0-9_]*))", "ANATOMIA_META_$1");
}
std::string template_match_key(const TemplateRule& rule) {
    constexpr std::array<std::string_view, 4> kLanguages{"cpp", "c_sharp", "typescript", "tsx"};
    return std::string(kLanguages.at(static_cast<std::size_t>(rule.language))) + '\0' +
           rule.pattern;
}
Expected<std::vector<PreparedTemplateMatcher>, DomainDiagnostic> prepare_template_matchers(
    std::span<const TemplateRule> templates) noexcept {
    std::vector<PreparedTemplateMatcher> result;
    for (const auto& rule : templates) {
        auto root = parse_template_ast(rule);
        if (!root) return Unexpected(root.error());
        result.push_back({template_match_key(rule), std::move(*root)});
    }
    return result;
}
// A recorded miss is distinct from a template that has never been evaluated.
void record_template_matches(std::span<const PreparedTemplateMatcher> templates,
                             std::span<FunctionNode> functions) {
    for (const auto& entry : templates)
        for (auto& fn : functions) {
            if (!fn.body_ast || stored_bindings(fn, entry.key)) continue;
            if (!fn.template_matches) fn.template_matches.emplace();
            const auto match = match_template_ast(*entry.root, *fn.body_ast);
            fn.template_matches->set(
                entry.key, match ? std::optional(serialize_bindings(*match)) : std::nullopt);
        }
}
Predicate compile_template(const TemplateRule& rule) {
    return Predicate{Predicate::TemplatePredicate{rule.id}};
}
// Prefer the live AST and fall back to stored bindings only after the body is detached.
Expected<std::optional<MatchResult>, DomainDiagnostic> match_template(
    const TemplateRule& rule, const FunctionNode& function) {
    if (function.body_ast) {
        const auto root = parse_template_ast(rule);
        if (!root) return Unexpected(root.error());
        return match_template_ast(**root, *function.body_ast);
    }
    const auto* saved = stored_bindings(function, template_match_key(rule));
    if (!saved || !*saved) return std::optional<MatchResult>{};
    MatchResult result;
    for (const auto& part : lapilli::text::js_split(**saved, ", ")) {
        const auto eq = part.find('=');
        if (eq != std::string::npos && eq > 0)
            result.bindings.set(part.substr(0, eq), part.substr(eq + 1));
    }
    return std::optional(std::move(result));
}
namespace {
Expected<std::optional<std::string>, DomainDiagnostic> bindings_for(const TemplateRule& rule,
                                                                    const FunctionNode& fn,
                                                                    const std::string& key,
                                                                    Root& root) {
    const auto* saved = stored_bindings(fn, key);
    if (saved) return *saved;
    if (!fn.body_ast) return std::optional<std::string>{};
    if (!root) {
        auto compiled = parse_template_ast(rule);
        if (!compiled) return Unexpected(compiled.error());
        root = std::move(*compiled);
    }
    if (const auto match = match_template_ast(*root, *fn.body_ast))
        return std::optional(serialize_bindings(*match));
    return std::optional<std::string>{};
}
} // namespace
Expected<std::vector<Violation>, DomainDiagnostic> evaluate_template(
    const TemplateRule& rule, std::span<const FunctionNode> functions,
    std::optional<std::string_view> rule_id) {
    const auto key = template_match_key(rule);
    const std::string id(rule_id.value_or(rule.id));
    std::vector<Violation> result;
    Root root;
    for (const auto& fn : functions) {
        if (!fn.id) continue;
        const auto value = bindings_for(rule, fn, key, root);
        if (!value) return Unexpected(value.error());
        const auto& binds = *value;
        if (rule.positive && !binds)
            result.push_back({id,
                              {*fn.id},
                              fn.name + " does not match required template \"" + rule.id + "\"",
                              ViolationSeverity::Warning});
        else if (!rule.positive && binds)
            result.push_back({id,
                              {*fn.id},
                              fn.name + " matches forbidden template \"" + rule.id + "\"" +
                                  (binds->empty() ? "" : " (" + *binds + ")"),
                              ViolationSeverity::Error});
    }
    return result;
}
TemplateResolver make_template_resolver(std::span<const TemplateRule> templates,
                                        std::span<const FunctionNode> functions) {
    return [templates, functions](
               std::string_view template_id, const graph::CodeGraphQuery&,
               std::string_view rule_id) -> Expected<std::vector<Violation>, DomainDiagnostic> {
        for (auto it = templates.rbegin(); it != templates.rend(); ++it)
            if (it->id == template_id) return evaluate_template(*it, functions, rule_id);
        return Unexpected(DomainDiagnostic{DomainError::UnknownTemplate,
                                           "unknown templateId: " + std::string(template_id)});
    };
}
} // namespace anatomia::domains
