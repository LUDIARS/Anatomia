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

std::string text(TSNode node, std::string_view source) {
    const auto start = ts_node_start_byte(node);
    return std::string(source.substr(start, ts_node_end_byte(node) - start));
}

// Fail closed on wrappers that could contain an unvisited definition.
template<class Visit>
void children(TSNode n, Visit visit) {
    const auto count = ts_node_named_child_count(n);
    for (uint32_t i = 0; i < count; ++i) {
        auto child = ts_node_named_child(n, i);
        if (!skipped(child)) visit(child);
    }
}

// The node starts on a token. Drop trailing ECMAScript trim whitespace
// from the signature prefix while preserving comments and internal spacing.
std::string signature_prefix(std::string_view bytes) {
    std::size_t end = 0;
    for (std::size_t i = 0; i < bytes.size();) {
        unsigned long cp{};
        const auto* data = reinterpret_cast<const unsigned char*>(bytes.data() + i);
        int n = UTF8_getc(data, static_cast<int>(bytes.size() - i), &cp);
        if (n <= 0) throw SourceError::encoding;
        i += n;
        if ((cp >= 9 && cp <= 13) || cp == 32 || cp == 0xa0 || cp == 0x1680 ||
            (cp >= 0x2000 && cp <= 0x200a) || cp == 0x2028 || cp == 0x2029 ||
            cp == 0x202f || cp == 0x205f || cp == 0x3000 || cp == 0xfeff) continue;
        end = i;
    }
    return std::string(bytes.substr(0, end));
}

struct Definitions {
    std::vector<TypeScriptDefinition> items;
    uint32_t previous = 0;

    void add(SourceAnchor anchor, TSNode fn, TSNode body, std::string_view source) {
        // Definitions are visited in order. Scan each line prefix only once.
        const auto point = ts_node_start_point(fn);
        const auto start = ts_node_start_byte(fn);
        uint32_t column = 0;
        auto from = start - point.column;
        if (!items.empty() && items.back().anchor.start_line == point.row) {
            column = items.back().start_column;
            from = previous;
        }
        for (unsigned char c : source.substr(from, start - from)) {
            if ((c & 0xc0) != 0x80) column += c >= 0xf0 ? 2 : 1;
        }
        previous = start;
        auto prefix = source.substr(start, ts_node_start_byte(body) - start);
        items.push_back({std::move(anchor), column, signature_prefix(prefix)});
    }
};

class Function {
    std::string_view source;
    std::map<std::string, std::string> bindings;
    unsigned params = 0, locals = 0;

    TSNode single{};
    TSNode body_node{};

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
            if (!bindings.emplace(text(id, source), label).second) throw SourceError::unsupported;
        }
        const auto count = ts_node_named_child_count(n);
        for (uint32_t i = 0; i < count; ++i) collect(ts_node_named_child(n, i), depth + 1);
    }

    std::string render(TSNode n, bool signature) const {
        static const std::set<std::string_view> header{
            "function_declaration", "identifier", "formal_parameters", "required_parameter",
            "type_annotation", "predefined_type", "method_definition", "arrow_function",
            "property_identifier", "private_property_identifier", "accessibility_modifier"};
        static const std::set<std::string_view> body{
            "statement_block", "return_statement", "lexical_declaration", "variable_declarator",
            "identifier", "binary_expression", "parenthesized_expression", "unary_expression",
            "true", "false", "null", "number", "this", "member_expression",
            "property_identifier", "expression_statement", "assignment_expression"};
        const auto type = kind(n);
        if (!(signature ? header : body).contains(type)) throw SourceError::unsupported;
        if (type == "accessibility_modifier" && kind(ts_node_parent(n)) != "method_definition")
            throw SourceError::unsupported;
        if (type == "identifier") {
            if (signature && ts_node_eq(n, single)) return "(param-name $p0)";
            auto name = text(n, source);
            if (signature && kind(ts_node_parent(n)) == "required_parameter")
                return "(param-name " + bindings.at(name) + ")";
            if (!signature) {
                const auto it = bindings.find(name);
                return "(id " + (it == bindings.end() ? name : it->second) + ")";
            }
        }
        if (!signature && (type == "true" || type == "false" || type == "null" || type == "this"))
            return "(lit " + text(n, source) + ")";
        std::string parts;
        const auto count = ts_node_child_count(n);
        for (uint32_t i = 0; i < count; ++i) {
            const auto child = ts_node_child(n, i);
            if (skipped(child) || (signature && ts_node_eq(child, body_node))) continue;
            if (type == "method_definition" && !ts_node_is_named(child) &&
                kind(child) != "static" && kind(child) != "async" &&
                kind(child) != "get" && kind(child) != "set") throw SourceError::unsupported;
            if (type == "statement_block" && kind(child) == "statement_block")
                throw SourceError::unsupported;
            if (ts_node_is_named(child)) parts += " " + render(child, signature);
            else parts += " (t " + text(child, source) + ")";
        }
        // Node's LITERAL_TYPES does not contain TypeScript's 'number'.
        // Its value falls through to the generic leaf spelling "(number)".
        if (parts.empty() && signature) parts = " " + text(n, source);
        return "(" + std::string(type) + parts + ")";
    }

public:
    explicit Function(std::string_view input) : source(input) {}

    void append(Definitions& out, TSNode fn, std::string_view path,
                const std::string& scope, std::string name) {
        body_node = field(fn, "body");
        if (ts_node_is_null(body_node)) throw SourceError::unsupported;
        single = field(fn, "parameter");
        if (!ts_node_is_null(single)) {
            if (kind(fn) != "arrow_function" || kind(single) != "identifier")
                throw SourceError::unsupported;
            bindings.emplace(text(single, source), "$p0");
        }
        collect(fn, 1);
        auto signature = "(sig (scope " + scope + ") " + render(fn, true) + ")";
        auto body = render(body_node, false);
        // extract.ts only takes block bodies. Validate expression bodies too:
        // silently skipping an expression containing a nested function loses IDs.
        if (kind(body_node) != "statement_block") {
            if (kind(fn) != "arrow_function") throw SourceError::unsupported;
            return;
        }
        auto ids = make_anchors(body, signature, path);
        if (!ids) throw SourceError::digest;
        NormalizedFunction normalized{std::move(signature), std::move(body), name,
                                      scope.empty() ? name : scope + "::" + name};
        out.add({std::move(normalized), std::move(*ids), ts_node_start_point(fn).row},
                fn, body_node, source);
    }
};

void class_member(Definitions& out, TSNode member, std::string_view source,
                  std::string_view path, const std::string& scope) {
    auto name = field(member, "name");
    if (kind(member) == "method_definition" &&
        (kind(name) == "property_identifier" || kind(name) == "private_property_identifier")) {
        Function(source).append(out, member, path, scope, text(name, source));
        return;
    }
    if (kind(member) != "public_field_definition" || kind(name) != "property_identifier")
        throw SourceError::unsupported;
    auto value = field(member, "value");
    children(member, [&](TSNode child) {
        if (ts_node_eq(child, name) || ts_node_eq(child, value) ||
            kind(child) == "accessibility_modifier") return;
        if (kind(child) != "type_annotation" || ts_node_named_child_count(child) != 1 ||
            kind(ts_node_named_child(child, 0)) != "predefined_type") throw SourceError::unsupported;
    });
    if (kind(value) == "arrow_function") {
        // Only a variable_declarator supplies the extracted arrow name.
        Function(source).append(out, value, path, scope, "<anonymous>");
    } else if (!ts_node_is_null(value) && kind(value) != "number" &&
               kind(value) != "true" && kind(value) != "false") {
        throw SourceError::unsupported;
    }
}

void declaration(Definitions& out, TSNode node, std::string_view source, std::string_view path) {
    if (kind(node) == "function_declaration") {
        auto name = field(node, "name");
        if (kind(name) != "identifier") throw SourceError::unsupported;
        Function(source).append(out, node, path, {}, text(name, source));
    } else if (kind(node) == "class_declaration") {
        auto name = field(node, "name");
        auto body = field(node, "body");
        if (kind(name) != "type_identifier" || kind(body) != "class_body")
            throw SourceError::unsupported;
        children(node, [&](TSNode child) {
            if (!ts_node_eq(child, name) && !ts_node_eq(child, body)) throw SourceError::unsupported;
        });
        const auto scope = text(name, source);
        children(body, [&](TSNode member) { class_member(out, member, source, path, scope); });
    } else if (kind(node) == "lexical_declaration" || kind(node) == "variable_declaration") {
        children(node, [&](TSNode binding) {
            auto name = field(binding, "name");
            auto value = field(binding, "value");
            if (kind(binding) != "variable_declarator" || kind(name) != "identifier" ||
                kind(value) != "arrow_function") throw SourceError::unsupported;
            children(binding, [&](TSNode child) {
                if (!ts_node_eq(child, name) && !ts_node_eq(child, value)) throw SourceError::unsupported;
            });
            Function(source).append(out, value, path, {}, text(name, source));
        });
    } else {
        throw SourceError::unsupported;
    }
}
}

std::expected<std::vector<TypeScriptDefinition>, SourceError>
typescript_definitions(std::string_view source, std::string_view location) try {
    auto tree = detail::parse_tree(source, location, tree_sitter_typescript());
    if (!tree) return std::unexpected(tree.error());
    Definitions result;
    children(ts_tree_root_node(tree->get()), [&](TSNode node) {
        if (kind(node) == "export_statement") {
            auto decl = field(node, "declaration");
            children(node, [&](TSNode child) {
                if (!ts_node_eq(child, decl)) throw SourceError::unsupported;
            });
            node = decl;
        }
        declaration(result, node, source, location);
    });
    return std::move(result.items);
} catch (SourceError error) {
    return std::unexpected(error);
}

std::expected<TranslationUnit, SourceError>
typescript_unit(std::string_view source, std::string_view location) {
    auto defs = typescript_definitions(source, location);
    if (!defs) return std::unexpected(defs.error());
    TranslationUnit result;
    result.reserve(defs->size());
    for (auto& def : *defs) result.push_back(std::move(def.anchor));
    return result;
}
}
