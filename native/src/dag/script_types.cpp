// Domain: static-anatomy
#include "script_types.hpp"

#include "ast_utils.hpp"

#include <algorithm>
#include <map>
#include <utility>

namespace anatomia::dag {
namespace {
using detail::field;
using detail::first_named;
using detail::is;
using detail::named;
using detail::text_of;

bool script_function(const AstNode* node) {
    return is(node, {"function_declaration", "function_expression",
                     "generator_function_declaration", "generator_function", "method_definition"});
}

bool return_boundary(const AstNode* node) {
    return script_function(node) || is(node, {"arrow_function", "class_body"});
}

std::optional<std::string> simple_name(const AstNode* node) {
    while (is(node, {"generic_type"})) {
        const auto* name = field(node, "name");
        node = name ? name : first_named(node);
    }
    if (is(node, {"identifier", "type_identifier"})) return node->text;
    if (is(node, {"member_expression"})) return text_of(field(node, "property"));
    if (is(node, {"nested_type_identifier"})) return text_of(field(node, "name"));
    return std::nullopt;
}

// Null in this map means conflicting evidence. A later match cannot make it unambiguous.
using Facts = std::map<std::string, std::optional<FieldInfo>, lapilli::text::JsLess>;
void record(Facts& facts, FieldInfo fact) {
    if (fact.name.empty() || (!fact.type && !fact.init_call)) return;
    auto [it, inserted] = facts.try_emplace(fact.name, fact);
    auto& prior = it->second;
    if (!inserted && prior && (prior->type != fact.type || prior->init_call != fact.init_call))
        prior.reset();
}

// An explicit annotation takes precedence over a constructor or factory call.
void initializer(Facts& facts, const AstNode* name, const AstNode* value,
                 const AstNode* annotation = nullptr) {
    if (!name) return;
    FieldInfo fact{.name = name->text, .type = simple_name(annotation)};
    if (fact.type && fact.type->empty()) fact.type.reset();
    if (!fact.type && is(value, {"new_expression"})) {
        fact.type = simple_name(field(value, "constructor"));
        if (fact.type && fact.type->empty()) return;
    } else if (!fact.type && is(value, {"call_expression"})) {
        const auto* callee = field(value, "function");
        if (is(callee, {"identifier"})) fact.init_call = callee->text;
    }
    record(facts, std::move(fact));
}

// Only parameters with visibility or readonly modifiers introduce members.
void parameter_properties(Facts& facts, const AstNode& member) {
    const auto* params = field(&member, "parameters");
    if (!params) return;
    for (const auto* param : params->named_children) {
        if (!param) continue;
        if (!named(param, {"accessibility_modifier"}) &&
            !std::ranges::any_of(param->children,
                                 [](const auto* n) { return is(n, {"readonly"}); }))
            continue;
        const auto info = script_param(*param);
        if (info && info->type && !info->type->empty())
            record(facts, FieldInfo{.name = info->name, .type = info->type});
    }
}

// Arrow functions capture this. A nested ordinary function or class has a different receiver.
void assignments(Facts& facts, const AstNode& body) {
    auto stack = body.named_children;
    while (!stack.empty()) {
        const auto* node = stack.back();
        stack.pop_back();
        if (!node || script_function(node) || is(node, {"class_declaration", "class"})) continue;
        if (node->type == "assignment_expression") {
            const auto* left = field(node, "left");
            const auto* property = field(left, "property");
            if (is(left, {"member_expression"}) && is(field(left, "object"), {"this"}) &&
                is(property, {"property_identifier"}))
                initializer(facts, property, field(node, "right"));
        }
        stack.insert(stack.end(), node->named_children.begin(), node->named_children.end());
    }
}

const AstNode* returned_object(const AstNode* statement) {
    const auto* value = first_named(statement);
    if (is(value, {"parenthesized_expression"})) {
        value = first_named(value);
    } else if (is(value, {"call_expression"})) {
        const auto* callee = field(value, "function");
        if (!callee || callee->text != "Object.freeze") return nullptr;
        value = first_named(field(value, "arguments"));
    }
    return is(value, {"object"}) ? value : nullptr;
}

const AstNode* return_owner(const AstNode* node) {
    for (auto* owner = node->parent; owner; owner = owner->parent) {
        if (owner->type == "class_body") return nullptr;
        if (return_boundary(owner)) return owner;
    }
    return nullptr;
}

std::optional<std::string> function_name(const AstNode* fn) {
    if (!fn || fn->type == "method_definition") return std::nullopt;
    if (const auto* name = field(fn, "name")) {
        return name->text;
    }
    if (is(fn, {"arrow_function", "function_expression"}) &&
        is(fn->parent, {"variable_declarator"}))
        return text_of(field(fn->parent, "name"));
    return std::nullopt;
}
// JsLess preserves the UTF-16 ordering used by the script frontend.
std::vector<FieldInfo> resolved_fields(Facts& facts) {
    std::vector<FieldInfo> fields;
    for (auto& [key, fact] : facts) {
        if (fact) fields.push_back(std::move(*fact));
    }
    return fields;
}
void collect_member(Facts& facts, const AstNode* member) {
    if (is(member, {"public_field_definition", "field_definition"})) {
        const auto* name = field(member, "name");
        initializer(facts, name ? name : field(member, "property"), field(member, "value"),
                    first_named(field(member, "type")));
    } else if (is(member, {"method_definition"})) {
        const auto* name = field(member, "name");
        if (name && name->text == "constructor") parameter_properties(facts, *member);
        if (const auto* block = field(member, "body")) {
            assignments(facts, *block);
        }
    }
}
} // namespace

std::string factory_type_name(std::string_view factory_name) {
    return std::string{factory_name} + "()";
}

// Flatten extends and implements in source order, dropping repeated names.
std::vector<std::string> script_bases(const AstNode& container) {
    const auto* heritage = named(&container, {"class_heritage"});
    std::vector<std::string> result;
    if (!heritage) return result;
    const auto add = [&result](const AstNode* node) {
        auto name = simple_name(node);
        if (name && !name->empty() && std::ranges::find(result, *name) == result.end())
            result.push_back(std::move(*name));
    };
    for (const auto* child : heritage->named_children) {
        if (is(child, {"extends_clause", "implements_clause"})) {
            for (const auto* base : child->named_children) {
                if (!is(base, {"type_arguments"})) add(base);
            }
        } else {
            add(child);
        }
    }
    return result;
}

std::optional<ParamInfo> script_param(const AstNode& param) {
    if (!is(&param, {"required_parameter", "optional_parameter"})) return std::nullopt;
    const auto* pattern = field(&param, "pattern");
    if (!is(pattern, {"identifier"})) return std::nullopt;
    return ParamInfo{.name = pattern->text,
                     .type = simple_name(first_named(field(&param, "type")))};
}

// Combine evidence across class fields, parameter properties and method bodies.
std::vector<FieldInfo> script_fields(const AstNode& container) {
    const auto* body = field(&container, "body");
    if (!body) body = named(&container, {"class_body"});
    if (!body) return {};
    Facts facts;
    for (const auto* member : body->named_children) {
        collect_member(facts, member);
    }
    return resolved_fields(facts);
}

// A return inside a nested function belongs to that function alone.
std::optional<std::string> factory_return_type(const AstNode& fn) {
    const auto name = function_name(&fn);
    const auto* body = field(&fn, "body");
    if (!name || name->empty() || !body) return std::nullopt;
    if (fn.type == "arrow_function" && body->type == "object") return factory_type_name(*name);
    AstNode::Children stack{body};
    while (!stack.empty()) {
        const auto* node = stack.back();
        stack.pop_back();
        if (node->type == "return_statement" && return_owner(node) == &fn && returned_object(node))
            return factory_type_name(*name);
        for (const auto* child : node->named_children) {
            if (child && !return_boundary(child)) stack.push_back(child);
        }
    }
    return std::nullopt;
}

// The object must itself be the result of a named factory.
std::optional<std::string> factory_method_owner(const AstNode& method) {
    auto* object = method.parent;
    if (is(object, {"pair"})) object = object->parent;
    if (!is(object, {"object"})) return std::nullopt;
    auto* carrier = object->parent;
    if (is(carrier, {"parenthesized_expression"})) carrier = carrier->parent;
    if (is(carrier, {"arguments"})) carrier = carrier->parent ? carrier->parent->parent : nullptr;
    if (!is(carrier, {"return_statement"}) || returned_object(carrier) != object)
        return std::nullopt;
    const auto name = function_name(return_owner(carrier));
    if (!name || name->empty()) return std::nullopt;
    return factory_type_name(*name);
}

std::optional<FunctionNode::Accessor> accessor_kind(const AstNode& node) {
    if (node.type != "method_definition") return std::nullopt;
    for (const auto* child : node.children) {
        if (is(child, {"get"})) return FunctionNode::Accessor::Get;
        if (is(child, {"set"})) return FunctionNode::Accessor::Set;
    }
    return std::nullopt;
}

} // namespace anatomia::dag
