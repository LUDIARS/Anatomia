// Domain: static-anatomy
#include "normalize.hpp"

#include "ast_utils.hpp"

#include <algorithm>
#include <functional>
#include <unordered_map>
#include <vector>

namespace anatomia::dag {
namespace {
using detail::collapse;
using detail::field;
using detail::is;
using detail::named;
using Names = std::unordered_map<std::string_view, std::string>;
using Bindings = std::unordered_map<const AstNode*, std::string>;

// For a nested declarator the inner binding wins over an outer identifier fallback.
const AstNode* binding(const AstNode* node) {
    const AstNode* fallback = nullptr;
    for (; node; node = field(node, "declarator")) {
        for (const auto* key : {"name", "pattern"}) {
            const auto* candidate = field(node, key);
            if (is(candidate, {"identifier"})) return candidate;
        }
        const auto* id = node->type == "identifier" ? node : named(node, {"identifier"});
        if (id) fallback = id;
    }
    return fallback;
}

const AstNode* parameter_list(const AstNode& fn) {
    if (const auto* params = field(&fn, "parameters")) {
        return params;
    }
    for (const auto* type : {"parameter_list", "formal_parameters"}) {
        auto candidates = fn.descendants_of_type(type);
        if (!candidates.empty()) return candidates.front();
    }
    return nullptr;
}

bool add_name(Names& map, const AstNode* candidate, std::string_view prefix) {
    const auto* id = binding(candidate);
    if (!id || id->text.empty() || map.contains(id->text)) return false;
    map.emplace(id->text, std::string{prefix} + std::to_string(map.size()));
    return true;
}

struct Renames {
    Names locals;
    Names params;

    explicit Renames(const AstNode& body) {
        if (body.parent) {
            if (const auto* list = parameter_list(*body.parent)) {
                for (const auto* param : list->named_children) add_name(params, param, "$p");
            } else {
                add_name(params, field(body.parent, "parameter"), "$p");
            }
        }
        detail::walk_named(body, std::bind_front(&Renames::collect, this));
    }

    // One function-wide map, including nested blocks. A declaration binds its
    // immediate declarators together, before walking their initializers.
    void declaration(const AstNode& node) {
        bool bound = false;
        for (const auto* child : node.named_children) {
            if (is(child, {"init_declarator", "identifier"}) && add_name(locals, child, "$v"))
                bound = true;
        }
        if (!bound) add_name(locals, &node, "$v");
    }
    void collect(const AstNode& node) {
        if (node.type == "declaration") {
            declaration(node);
        } else if (node.type == "lexical_declaration") {
            for (const auto* child : node.named_children) {
                if (is(child, {"variable_declarator"})) add_name(locals, child, "$v");
            }
        } else if (is(&node, {"init_declarator", "variable_declarator"})) {
            add_name(locals, &node, "$v");
        }
    }

    std::string_view identifier(std::string_view text) const {
        if (const auto it = locals.find(text); it != locals.end()) {
            return it->second;
        }
        if (const auto it = params.find(text); it != params.end()) {
            return it->second;
        }
        return text;
    }
};

Bindings parameter_bindings(const AstNode& fn) {
    auto* root = parameter_list(fn);
    if (!root) root = field(&fn, "parameter");
    Bindings result;
    const auto bind = [&result](const AstNode* candidate) {
        if (const auto* id = binding(candidate)) {
            result.insert_or_assign(id, "$p" + std::to_string(result.size()));
        }
    };
    if (is(root, {"parameter_list", "formal_parameters"})) {
        for (const auto* param : root->named_children) bind(param);
    } else {
        bind(root);
    }
    return result;
}

bool ignored(const AstNode* node, const AstNode* excluded) {
    return !node || node == excluded || node->is_extra || node->type == "comment";
}

// Literals differ between grammars. In particular a TS number is a generic leaf.
bool emit_atom(const AstNode& node, const Renames& names, std::string& output) {
    if (node.type == "identifier") {
        output.append("(id ").append(names.identifier(node.text)).append(")");
    } else if (is(&node, {"field_identifier", "type_identifier", "namespace_identifier",
                          "primitive_type", "qualified_identifier", "scoped_identifier"})) {
        output.append("(sym ").append(node.text).append(")");
    } else if (is(&node, {"number_literal", "integer_literal", "real_literal", "string_literal",
                          "raw_string_literal", "char_literal", "character_literal", "true",
                          "false", "null", "nullptr", "this", "concatenated_string"})) {
        output.append("(lit ").append(node.text).append(")");
    } else {
        return false;
    }
    return true;
}

struct Frame {
    const AstNode* node;
    std::size_t index = 0;
    bool has_children = false;
};

void emit_child(std::vector<Frame>& stack, std::string& out, const AstNode* body, bool in_body) {
    auto& frame = stack.back();
    const auto* child = frame.node->children[frame.index++];
    if (ignored(child, body)) return;
    if (child->is_named) {
        frame.has_children = true;
        out += ' ';
        stack.push_back({.node = child});
        return;
    }
    const auto text = in_body ? lapilli::text::js_trim(child->text) : collapse(child->text);
    if (text.empty()) return;
    frame.has_children = true;
    out.append(" (t ").append(text).append(")");
}

void emit_leaf(std::string& out, const AstNode& node, const Bindings& bindings) {
    if (const auto it = bindings.find(&node); it != bindings.end()) {
        out.resize(out.size() - node.type.size());
        out.append("param-name ").append(it->second);
    } else if (auto text = collapse(node.text); !text.empty()) {
        out.append(" ").append(text);
    }
}

// A single output buffer keeps deep expression chains linear. In a signature,
// only the exact binding nodes are anonymized, never uses in defaults or types.
std::string emit(const AstNode& root, const Renames* names, const AstNode* body,
                 const Bindings& bindings) {
    if (ignored(&root, body)) return {};
    std::string out;
    std::vector<Frame> stack{{.node = &root}};
    while (!stack.empty()) {
        auto& frame = stack.back();
        const auto& node = *frame.node;
        if (frame.index == 0) {
            if (names && emit_atom(node, *names, out)) {
                stack.pop_back();
                continue;
            }
            out.append("(").append(node.type);
        }
        if (node.children.size() > frame.index) {
            emit_child(stack, out, body, names != nullptr);
            continue;
        }
        if (!names && !frame.has_children) emit_leaf(out, node, bindings);
        out += ')';
        stack.pop_back();
    }
    return out;
}

// Prefer the declarator chain to incidental names such as parameter types.
std::string scope_name(const AstNode& fn) {
    if (const auto* name = field(&fn, "name")) {
        return collapse(name->text);
    }
    const auto* decl = field(&fn, "declarator");
    if (!decl) return {};
    AstNode::Children stack{decl};
    while (!stack.empty()) {
        const auto* node = stack.back();
        stack.pop_back();
        if (is(node, {"identifier", "field_identifier", "qualified_identifier", "operator_name",
                      "destructor_name"}))
            return collapse(node->text);
        const auto* inner = field(node, "declarator");
        for (auto it = node->named_children.rbegin(); it != node->named_children.rend(); ++it) {
            if (*it && *it != inner) stack.push_back(*it);
        }
        if (inner) stack.push_back(inner);
    }
    return {};
}

// Build the lexical scope from outermost owner to innermost owner.
std::string enclosing_scope(const AstNode& fn) {
    std::vector<std::string> names;
    for (const auto* node = fn.parent; node; node = node->parent) {
        if (is(node,
               {"class_specifier", "struct_specifier", "class_declaration", "struct_declaration",
                "interface_declaration", "namespace_definition", "class", "interface_body"})) {
            if (const auto* name = field(node, "name")) {
                names.push_back(collapse(name->text));
            }
        } else if (is(node,
                      {"function_definition", "method_declaration", "constructor_declaration",
                       "destructor_declaration", "operator_declaration", "local_function_statement",
                       "function_declaration", "method_definition"})) {
            if (auto name = scope_name(*node); !name.empty()) {
                names.push_back(std::move(name));
            }
        }
    }
    std::ranges::reverse(names);
    return lapilli::text::js_join(names, "::");
}
} // namespace

std::string normalize(const AstNode& node) {
    const Renames names{node};
    return emit(node, &names, nullptr, {});
}

std::string normalize_signature_shape(const AstNode& body_node) {
    if (!body_node.parent) return "(sig)";
    const auto& fn = *body_node.parent;
    return "(sig (scope " + enclosing_scope(fn) + ") " +
           emit(fn, nullptr, &body_node, parameter_bindings(fn)) + ")";
}

} // namespace anatomia::dag
