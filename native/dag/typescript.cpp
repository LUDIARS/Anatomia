#include "typescript.hpp"
#include "parse_tree.hpp"
#include <map>
#include <set>

extern "C" const TSLanguage* tree_sitter_typescript();

namespace anatomia::dag {
namespace {
std::string_view kind(TSNode n) {
    return ts_node_is_null(n) ? "" : ts_node_type(n);
}

TSNode field(TSNode n, std::string_view key) {
    return ts_node_child_by_field_name(n, key.data(), key.size());
}

bool skipped(TSNode n) {
    return ts_node_is_extra(n) || kind(n) == "comment";
}

class Function {
    std::string_view source;
    std::map<std::string, std::string> bindings;
    unsigned params = 0, locals = 0;

    std::string text(TSNode n) const {
        const auto start = ts_node_start_byte(n);
        return std::string(source.substr(start, ts_node_end_byte(n) - start));
    }

    // Bind before emitting, as in normalize.ts. Ambiguous rebinding and
    // destructuring are outside this flat function-body contract.
    void collect(TSNode n, unsigned depth) {
        if (depth > 128) throw SourceError::depth;
        if (skipped(n)) return;
        const auto type = kind(n);
        if (type == "required_parameter" || type == "variable_declarator") {
            const bool param = type == "required_parameter";
            auto id = field(n, param ? "pattern" : "name");
            if (kind(id) != "identifier" || (param && !ts_node_is_null(field(n, "value"))))
                throw SourceError::unsupported;
            auto label = param ? "$p" + std::to_string(params++) : "$v" + std::to_string(locals++);
            if (!bindings.emplace(text(id), label).second) throw SourceError::unsupported;
        }
        const auto count = ts_node_named_child_count(n);
        for (uint32_t i = 0; i < count; ++i) collect(ts_node_named_child(n, i), depth + 1);
    }

    std::string render(TSNode n, bool signature) const {
        static const std::set<std::string_view> header{
            "function_declaration", "identifier", "formal_parameters", "required_parameter",
            "type_annotation", "predefined_type"};
        static const std::set<std::string_view> body{
            "statement_block", "return_statement", "lexical_declaration", "variable_declarator",
            "identifier", "binary_expression", "parenthesized_expression", "unary_expression",
            "true", "false", "null", "number"};
        const auto type = kind(n);
        if (!(signature ? header : body).contains(type)) throw SourceError::unsupported;
        if (type == "identifier") {
            auto name = text(n);
            if (signature && kind(ts_node_parent(n)) == "required_parameter")
                return "(param-name " + bindings.at(name) + ")";
            if (!signature) {
                const auto it = bindings.find(name);
                return "(id " + (it == bindings.end() ? name : it->second) + ")";
            }
        }
        if (!signature && (type == "true" || type == "false" || type == "null"))
            return "(lit " + text(n) + ")";
        std::string parts;
        const auto count = ts_node_child_count(n);
        for (uint32_t i = 0; i < count; ++i) {
            const auto child = ts_node_child(n, i);
            if (skipped(child) || (signature && kind(child) == "statement_block")) continue;
            if (type == "statement_block" && kind(child) == "statement_block")
                throw SourceError::unsupported;
            if (ts_node_is_named(child)) parts += " " + render(child, signature);
            else parts += " (t " + text(child) + ")";
        }
        // Node's LITERAL_TYPES does not contain TypeScript's 'number'.
        // Its value falls through to the generic leaf spelling "(number)".
        if (parts.empty() && signature) parts = " " + text(n);
        return "(" + std::string(type) + parts + ")";
    }

public:
    explicit Function(std::string_view input) : source(input) {}

    SourceAnchor anchor(TSNode fn, std::string_view path) {
        if (kind(fn) != "function_declaration") throw SourceError::unsupported;
        auto name = field(fn, "name");
        auto body = field(fn, "body");
        if (kind(name) != "identifier" || kind(body) != "statement_block")
            throw SourceError::unsupported;
        collect(fn, 1);
        NormalizedFunction normalized{"(sig (scope ) " + render(fn, true) + ")",
                                      render(body, false), text(name), text(name)};
        auto ids = make_anchors(normalized.body, normalized.signature, path);
        if (!ids) throw SourceError::digest;
        return {std::move(normalized), std::move(*ids), ts_node_start_point(fn).row};
    }
};
}

std::expected<TranslationUnit, SourceError>
typescript_unit(std::string_view source, std::string_view location) try {
    auto tree = detail::parse_tree(source, location, tree_sitter_typescript());
    if (!tree) return std::unexpected(tree.error());
    const auto root = ts_tree_root_node(tree->get());
    TranslationUnit result;
    const auto count = ts_node_named_child_count(root);
    for (uint32_t i = 0; i < count; ++i) {
        auto node = ts_node_named_child(root, i);
        if (skipped(node)) continue;
        if (kind(node) == "export_statement") node = field(node, "declaration");
        result.push_back(Function(source).anchor(node, location));
    }
    return result;
} catch (SourceError error) {
    return std::unexpected(error);
}
}
