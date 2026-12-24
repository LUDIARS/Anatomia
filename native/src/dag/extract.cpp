// Domain: static-anatomy
#include "extract.hpp"

#include "ast_utils.hpp"
#include "context_labels.hpp"
#include "freeze.hpp"
#include "script_types.hpp"

#include <algorithm>
#include <utility>

namespace anatomia::dag {
namespace {
using detail::field;
using detail::first_named;
using detail::is;
using detail::named;
using detail::text_of;

bool definition(const AstNode* node) {
    return is(node, {"function_definition", "method_declaration", "constructor_declaration",
                     "destructor_declaration", "operator_declaration", "local_function_statement",
                     "function_declaration", "method_definition", "arrow_function",
                     "function_expression"});
}

bool container(const AstNode* node) {
    return is(node, {"class_specifier", "struct_specifier", "class_declaration",
                     "struct_declaration", "interface_declaration", "record_declaration",
                     "record_struct_declaration", "class", "abstract_class_declaration"});
}

SourceRange range_of(const AstNode& node, std::string_view path) {
    return {.start = {.line = node.start_position.row, .column = node.start_position.column},
            .end = {.line = node.end_position.row, .column = node.end_position.column},
            .file_path = std::string{path}};
}

const AstNode* body_of(const AstNode& node) {
    const std::initializer_list<std::string_view> blocks{"compound_statement", "block",
                                                         "statement_block"};
    const auto* body = field(&node, "body");
    return is(body, blocks) ? body : named(&node, blocks);
}

// An unnamed script function only inherits a direct variable binding.
std::string function_name(const AstNode* node) {
    if (const auto* name = field(node, "name")) {
        return name->text;
    }
    if (const auto* decl = field(node, "declarator")) {
        if (auto name = find_declarator_name(*decl); name && !name->empty()) {
            return *name;
        }
    }
    if (is(node, {"arrow_function", "function_expression"}) &&
        is(node->parent, {"variable_declarator"})) {
        if (const auto* name = field(node->parent, "name")) {
            return name->text;
        }
    }
    return "<anonymous>";
}

std::optional<std::string> container_name(const AstNode* node) {
    if (const auto* name = field(node, "name")) {
        return simple_type_name(name).value_or(name->text);
    }
    return text_of(named(node, {"type_identifier", "identifier"}));
}

const AstNode* function_declarator(const AstNode& node) {
    for (auto* decl = field(&node, "declarator"); decl; decl = field(decl, "declarator")) {
        if (decl->type == "function_declarator") return decl;
    }
    return nullptr;
}

std::optional<std::string> qualified_scope(const AstNode& node) {
    const auto* name = field(function_declarator(node), "declarator");
    if (!is(name, {"qualified_identifier", "scoped_identifier"})) return std::nullopt;
    const auto* scope = field(name, "scope");
    if (is(scope, {"namespace_identifier", "type_identifier", "identifier"})) return scope->text;
    return simple_type_name(scope);
}

// Prefer an explicit scope or factory owner over an enclosing declaration.
std::optional<std::string> enclosing_type(const AstNode& node) {
    if (auto scope = qualified_scope(node); scope && !scope->empty()) {
        return scope;
    }
    if (auto owner = factory_method_owner(node)) {
        return owner;
    }
    for (auto* parent = node.parent; parent; parent = parent->parent) {
        if (container(parent)) {
            if (auto name = container_name(parent); name && !name->empty()) {
                return name;
            }
        }
    }
    return std::nullopt;
}

OptionalNullable<std::string> element_type(const AstNode* type) {
    if (auto element = template_element_name(type)) {
        return *element;
    }
    return nullptr;
}

// Declarator chains identify C++ parameters, C# uses a name field, and
// script parameters carry their own optional type annotations.
std::optional<ParamInfo> parameter(const AstNode& param) {
    std::optional<std::string> name;
    if (param.type == "parameter_declaration") {
        const auto* decl = field(&param, "declarator");
        if (!decl) return std::nullopt;
        name = find_declarator_name(*decl);
        if (!name || name->empty()) return std::nullopt;
    } else if (param.type == "parameter") {
        name = text_of(field(&param, "name"));
        if (!name) return std::nullopt;
    } else {
        return script_param(param);
    }
    const auto* type = field(&param, "type");
    return ParamInfo{.name = std::move(*name),
                     .type = simple_type_name(type),
                     .element_type = element_type(type)};
}

std::vector<ParamInfo> parameters(const AstNode& node) {
    auto* list = field(&node, "parameters");
    if (!list) {
        const auto* decl = function_declarator(node);
        list = named(decl ? decl : &node, {"parameter_list"});
    }
    if (!list) return {};
    std::vector<ParamInfo> result;
    for (const auto* param : list->named_children) {
        if (!param) continue;
        if (auto info = parameter(*param)) {
            result.push_back(std::move(*info));
        }
    }
    return result;
}

std::vector<std::string> bases(const AstNode& node) {
    const auto* list = named(&node, {"base_class_clause", "base_list"});
    if (!list) return {};
    std::vector<std::string> result;
    for (const auto* child : list->named_children) {
        auto name = simple_type_name(child);
        if (name && !name->empty() && std::ranges::find(result, *name) == result.end())
            result.push_back(std::move(*name));
    }
    return result;
}

std::optional<std::string> member_name(const AstNode& member) {
    if (const auto* decl = field(&member, "declarator")) {
        if (auto name = find_declarator_name(*decl); name && !name->empty()) {
            return name;
        }
    }
    return text_of(named(&member, {"field_identifier", "identifier"}));
}

// Keep only members with a useful receiver or container element type.
void add_field(std::vector<FieldInfo>& result, const std::optional<std::string>& name,
               const AstNode* type) {
    if (!name || name->empty()) return;
    auto simple = simple_type_name(type);
    auto element = template_element_name(type);
    if ((!simple || simple->empty()) && (!element || element->empty())) return;
    FieldInfo info{.name = *name, .type = std::move(simple), .element_type = nullptr};
    if (element) info.element_type = std::move(*element);
    result.push_back(std::move(info));
}

// C# can declare several fields in the same variable declaration.
void add_member(std::vector<FieldInfo>& result, const AstNode* member) {
    if (is(member, {"property_declaration"})) {
        add_field(result, text_of(field(member, "name")), field(member, "type"));
        return;
    }
    if (!is(member, {"field_declaration"}) || function_declarator(*member) ||
        named(member, {"function_declarator"}))
        return;
    const auto* variables = named(member, {"variable_declaration"});
    if (!variables) {
        add_field(result, member_name(*member), field(member, "type"));
        return;
    }
    for (const auto* decl : variables->named_children) {
        if (!is(decl, {"variable_declarator"})) continue;
        auto* name = field(decl, "name");
        if (!name) name = first_named(decl);
        if (is(name, {"identifier"})) add_field(result, name->text, field(variables, "type"));
    }
}

std::vector<FieldInfo> fields(const AstNode& node) {
    const auto* list = named(&node, {"field_declaration_list", "declaration_list"});
    if (!list) return {};
    std::vector<FieldInfo> result;
    for (const auto* member : list->named_children) add_member(result, member);
    return result;
}

// Keep only the chain of names and calls, excluding unstable argument expressions.
std::string callee_context(const AstNode& root) {
    std::string out;
    std::vector<std::variant<const AstNode*, std::string_view>> pending{&root};
    while (!pending.empty()) {
        auto part = pending.back();
        pending.pop_back();
        if (const auto* literal = std::get_if<std::string_view>(&part)) {
            out.append(*literal);
            continue;
        }
        const auto* node = std::get<const AstNode*>(part);
        if (is(node, {"identifier", "property_identifier", "type_identifier"})) {
            out.append(node->text);
            continue;
        }
        if (node->type == "member_expression") {
            const auto* object = field(node, "object");
            const auto* property = field(node, "property");
            if (object && property) {
                pending.emplace_back(property);
                pending.emplace_back(".");
                pending.emplace_back(object);
                continue;
            }
        } else if (node->type == "call_expression") {
            if (const auto* callee = field(node, "function")) {
                pending.emplace_back("()");
                pending.emplace_back(callee);
                continue;
            }
        }
        out.append(node->type);
    }
    return out;
}

// Use the containing argument range so nested callbacks retain the outer slot.
std::optional<std::string> callback(const Tree& tree, const AstNode& args, const AstNode& node) {
    auto* callee = field(args.parent, "function");
    if (!callee) callee = field(args.parent, "constructor");
    if (!callee) return std::nullopt;
    const auto end = tree.node_info(node)->end_index;
    const auto& children = args.named_children;
    for (std::size_t slot = 0; slot < children.size(); ++slot) {
        const auto* arg = children[slot];
        if (arg->start_index > node.start_index || end > tree.node_info(*arg)->end_index) continue;
        auto name = callee_context(*callee);
        if (args.parent->type == "new_expression") name.insert(0, "new ");
        return lapilli::json::stringify(
            Json::array({"callback", name, slot, argument_labels(children, slot)}));
    }
    return std::nullopt;
}

// Labels run from the outermost declaration to the callback or function itself.
void add_owner(std::vector<std::string>& parts, const AstNode* current) {
    if (definition(current)) {
        const auto name = function_name(current);
        if (name != "<anonymous>") parts.push_back("function:" + name);
    }
    if (is(current, {"variable_declarator", "class_declaration", "class_expression",
                     "namespace_definition", "internal_module"})) {
        if (const auto* owner = field(current, "name")) {
            parts.push_back(current->type + ":" + owner->text);
        }
    }
}

void add_branch(std::vector<std::string>& parts, const AstNode* current) {
    auto label = nested_preprocessor_label(*current);
    if (!label && (definition(current) ||
                   is(current, {"class_declaration", "struct_declaration", "interface_declaration",
                                "record_declaration", "namespace_declaration",
                                "file_scoped_namespace_declaration"}))) {
        label = flat_directive_label(*current);
    }
    if (label) parts.push_back(std::move(*label));
}

std::vector<std::string> declaration_context(const Tree& tree, const AstNode& node) {
    std::vector<std::string> parts;
    for (const auto* current = &node; current; current = current->parent) {
        add_owner(parts, current);
        add_branch(parts, current);
        if (is(current, {"pair", "public_field_definition", "field_definition"})) {
            auto* key = field(current, "key");
            if (!key) key = field(current, "name");
            if (is(key, {"property_identifier", "identifier", "string", "number"}))
                parts.push_back("property:" + key->text);
        }
        if (current->type == "arguments") {
            if (auto value = callback(tree, *current, node)) {
                parts.push_back(std::move(*value));
            }
        }
    }
    std::ranges::reverse(parts);
    return parts;
}
// Indices are UTF-16 offsets, including in signatures containing astral characters.
FunctionNode extract_one(const Tree& tree, const AstNode& node, const AstNode& body,
                         std::string_view file_path) {
    FunctionNode fn;
    fn.name = function_name(&node);
    const auto offset = body.start_index - node.start_index;
    fn.signature = lapilli::text::js_trim(
        lapilli::text::js_slice(node.text, 0, static_cast<long long>(offset)));
    fn.lexical_context = declaration_context(tree, node);
    fn.enclosing_type = enclosing_type(node);
    auto params = parameters(node);
    if (!params.empty()) fn.params = std::move(params);
    const auto* type = field(&node, "type");
    auto returns = simple_type_name(type);
    if (!returns) returns = factory_return_type(node);
    if (returns && !returns->empty()) fn.return_type = std::move(*returns);
    auto element = template_element_name(type);
    if (element && !element->empty()) fn.return_element_type = std::move(*element);
    fn.accessor = accessor_kind(node);
    fn.source_range = range_of(node, file_path);
    fn.body_ast = freeze_body(body);
    return fn;
}

const AstNode* last_named(const AstNode& node) {
    return node.named_children.empty() ? nullptr : node.named_children.back();
}
} // namespace

std::optional<std::string> find_declarator_name(const AstNode& node) {
    const std::initializer_list<std::string_view> names{"identifier",           "field_identifier",
                                                        "qualified_identifier", "operator_name",
                                                        "destructor_name",      "type_identifier"};
    // Prioritize the explicit declarator, then direct names, then nested declarators.
    AstNode::Children stack{&node};
    while (!stack.empty()) {
        const auto* current = stack.back();
        stack.pop_back();
        if (is(current, names)) return current->text;
        const auto* inner = field(current, "declarator");
        const auto& children = current->named_children;
        for (auto it = children.rbegin(); it != children.rend(); ++it) {
            if (*it && *it != inner && (*it)->type.ends_with("_declarator")) stack.push_back(*it);
        }
        if (const auto* direct = named(current, names)) {
            stack.push_back(direct);
        }
        if (inner) stack.push_back(inner);
    }
    return std::nullopt;
}

// Unwrap qualifiers iteratively and stop at a nominal type.
std::optional<std::string> simple_type_name(const AstNode* type_node) {
    while (type_node) {
        if (is(type_node, {"type_identifier", "identifier"})) return type_node->text;
        if (type_node->type == "generic_name") return text_of(named(type_node, {"identifier"}));
        const auto* next = field(type_node, "name");
        if (type_node->type == "template_type") {
            if (!next) next = named(type_node, {"type_identifier"});
        } else if (is(type_node,
                      {"qualified_identifier", "scoped_identifier", "scoped_type_identifier"})) {
            if (!next) next = last_named(*type_node);
        } else {
            return std::nullopt;
        }
        type_node = next;
    }
    return std::nullopt;
}

// Read the first argument of a C++ template or a C# generic.
std::optional<std::string> template_element_name(const AstNode* type_node) {
    const std::initializer_list<std::string_view> templates{"template_type", "generic_name"};
    const auto* type = is(type_node, templates) ? type_node : named(type_node, templates);
    const auto* args = named(type, {"template_argument_list", "type_argument_list"});
    if (!args) return std::nullopt;
    for (const auto* arg : args->named_children) {
        if (!arg) continue;
        if (arg->type != "type_descriptor") return simple_type_name(arg);
        const auto* inner = field(arg, "type");
        return simple_type_name(
            inner ? inner
                  : named(arg, {"type_identifier", "qualified_identifier", "template_type"}));
    }
    return std::nullopt;
}

// Collect declaration metadata even when a type has no executable members.
std::vector<TypeDecl> extract_type_decls(const Tree& tree, std::string_view file_path) {
    std::vector<TypeDecl> result;
    detail::walk_named(tree.root_node(), [&](const AstNode& node) {
        if (!container(&node)) return;
        auto name = container_name(&node);
        if (!name || name->empty()) return;
        const bool script = named(&node, {"class_body"}) != nullptr;
        auto& type = result.emplace_back();
        type.name = std::move(*name);
        type.bases = script ? script_bases(node) : bases(node);
        type.file_path = file_path;
        type.source_range = range_of(node, file_path);
        auto members = script ? script_fields(node) : fields(node);
        if (!members.empty()) type.fields = std::move(members);
    });
    return result;
}

std::vector<FunctionNode> extract_functions(const Tree& tree, std::string_view file_path) {
    std::vector<FunctionNode> result;
    detail::walk_named(tree.root_node(), [&](const AstNode& node) {
        if (!definition(&node)) return;
        const auto* body = body_of(node);
        if (!body) return;
        result.push_back(extract_one(tree, node, *body, file_path));
    });
    return result;
}
} // namespace anatomia::dag
