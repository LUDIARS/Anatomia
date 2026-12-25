#include "dag/ast_utils.hpp"
#include "dag/extract.hpp"
#include "graph/build.hpp"
#include "graph/detail.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace anatomia::graph {
namespace {
using dag::detail::field;
using dag::detail::first_named;
using dag::detail::is;
using Chain = std::optional<std::vector<std::string>>;

// Follow qualified names without consuming stack space for long member chains.
const AstNode* terminal(const AstNode* node) {
    while (node) {
        if (is(node, {"identifier", "field_identifier", "property_identifier", "type_identifier"}))
            return node;
        const auto* next = field(node, "name");
        if (is(node, {"qualified_identifier", "scoped_identifier"}) && !next &&
            !node->named_children.empty())
            next = node->named_children.back();
        if (is(node, {"field_expression"}) && field(node, "field")) next = field(node, "field");
        if (is(node, {"member_expression"}) && field(node, "property"))
            next = field(node, "property");
        node = next;
    }
    return nullptr;
}

bool is_assignment_lhs(const AstNode& node) {
    const auto* parent = node.parent;
    if (!is(parent, {"assignment_expression", "compound_assignment_expression",
                     "augmented_assignment_expression"}))
        return false;
    const auto* left = field(parent, "left");
    return (left ? left : first_named(parent)) == &node;
}

const AstNode* receiver_of(const AstNode* node) {
    if (is(node, {"member_expression"})) return field(node, "object");
    if (is(node, {"field_expression"})) return field(node, "argument");
    if (is(node, {"member_access_expression"})) return field(node, "expression");
    return nullptr;
}
// Record members inside out. Stop rather than guessing the type of an opaque expression.
Chain receiver_chain(const AstNode* node) {
    std::vector<std::string> parts;
    while (node) {
        if (is(node, {"identifier", "this", "this_expression"})) {
            parts.push_back(node->type == "identifier" ? node->text : "this");
            std::ranges::reverse(parts);
            return parts;
        }
        const AstNode* member = nullptr;
        if (node->type == "member_expression") {
            member = field(node, "property");
            if (!is(member, {"property_identifier"})) return std::nullopt;
        } else if (node->type == "field_expression") {
            member = field(node, "field");
            if (!is(member, {"field_identifier", "identifier"})) return std::nullopt;
        } else if (node->type == "member_access_expression") {
            member = field(node, "name");
            if (!is(member, {"identifier"})) return std::nullopt;
        } else
            return std::nullopt;
        parts.push_back(member->text);
        node = receiver_of(node);
    }
    return std::nullopt;
}

std::optional<CallSite> call_site(const AstNode* node) {
    if (!is(node, {"call_expression", "invocation_expression"})) return std::nullopt;
    const auto* fn = field(node, "function");
    if (!fn) fn = field(node, "method");
    const auto* name = terminal(fn);
    if (!name || name->text.empty()) return std::nullopt;
    auto receiver = receiver_chain(receiver_of(fn));
    // An opaque script receiver is distinct from a free call of the same name.
    if (!receiver && is(fn, {"member_expression"})) receiver.emplace();
    return CallSite{name->text, std::move(receiver)};
}

std::optional<CallSite> property_read(const AstNode& node) {
    const auto* property = field(&node, "property");
    if (!is(property, {"property_identifier"}) || is_assignment_lhs(node)) return std::nullopt;
    if (is(node.parent, {"call_expression"}) && field(node.parent, "function") == &node)
        return std::nullopt;
    auto receiver = receiver_chain(field(&node, "object"));
    if (!receiver) return std::nullopt;
    return CallSite{property->text, std::move(receiver)};
}

// The three grammars store declarators and initializers under different fields.
void collect_locals(FunctionEdgeInfo& info, const AstNode& decl) {
    const auto* type_node = field(&decl, "type");
    const auto type = dag::simple_type_name(type_node);
    const auto elem = dag::template_element_name(type_node);
    const auto record = [&](const std::string& name, const AstNode* node) {
        if (type) info.symbol_types.set(name, *type);
        if (elem) info.container_elem.set(name, *elem);
        if (!type && !elem) {
            if (auto site = call_site(field(node, "value")))
                info.call_locals.push_back(
                    {name, std::move(site->receiver), std::move(site->name)});
        }
    };
    if (decl.type == "declaration") {
        for (const auto* d : decl.children_for_field_name("declarator")) {
            if (!d) continue;
            if (auto name = dag::find_declarator_name(*d); detail::present(name)) {
                record(*name, d);
            }
        }
    } else {
        for (const auto* d : decl.named_children) {
            if (!is(d, {"variable_declarator"})) continue;
            const auto* name = field(d, "name");
            if (!name) name = first_named(d);
            if (is(name, {"identifier"})) record(name->text, d);
        }
    }
}

void collect_range(FunctionEdgeInfo& info, const AstNode& loop) {
    const auto* decl = field(&loop, "declarator");
    if (!decl) return;
    const auto name = dag::find_declarator_name(*decl);
    if (!detail::present(name)) return;
    RangeFor range;
    range.loop_var = *name;
    const auto* type = field(&loop, "type");
    if (type && type->type != "placeholder_type_specifier")
        range.explicit_type = dag::simple_type_name(type);
    const auto* right = field(&loop, "right");
    if (is(right, {"identifier"})) range.container = right->text;
    if (auto site = call_site(right))
        range.container_call =
            RangeFor::ContainerCall{std::move(site->receiver), std::move(site->name)};
    info.range_fors.push_back(std::move(range));
}

// Each fact family keeps its independent first-seen order during the same preorder walk.
struct BodyFacts {
    std::set<std::pair<std::string, Chain>> calls;
    std::set<std::pair<std::string, Chain>> properties;
    lapilli::OrderedSet<std::string> reads;
    lapilli::OrderedSet<std::string> writes;

    // Keep field reads distinct from property getters and assignment targets.
    void collect(FunctionEdgeInfo& info, const AstNode& node) {
        if (auto site = call_site(&node)) {
            if (calls.emplace(site->name, site->receiver).second)
                info.calls.push_back(std::move(*site));
        } else if (is(&node, {"field_expression", "member_access_expression"})) {
            const auto* name = field(&node, "field");
            if (!name) name = field(&node, "name");
            if (is(name, {"identifier", "field_identifier"}) && !name->text.empty())
                (is_assignment_lhs(node) ? writes : reads).add(name->text);
        } else if (node.type == "member_expression") {
            if (auto read = property_read(node);
                read && properties.emplace(read->name, read->receiver).second) {
                if (!info.property_reads) info.property_reads.emplace();
                info.property_reads->push_back(std::move(*read));
            }
        } else if (is(&node, {"declaration", "variable_declaration", "lexical_declaration"}))
            collect_locals(info, node);
        else if (node.type == "for_range_loop")
            collect_range(info, node);
    }
};
} // namespace

// Seed the table with parameters and collect detached facts before the AST is released.
std::optional<FunctionEdgeInfo> extract_function_edge_info(const FunctionNode& fn) {
    if (!fn.id || fn.id->value.empty() || !fn.body_ast) return std::nullopt;
    FunctionEdgeInfo info;
    info.anchor_id = *fn.id;
    if (detail::present(fn.enclosing_type)) info.self_type = fn.enclosing_type;
    if (fn.params)
        for (const auto& p : *fn.params) {
            if (detail::present(p.type)) info.symbol_types.set(p.name, *p.type);
            if (auto element = detail::nonempty(p.element_type))
                info.container_elem.set(p.name, *element);
        }
    BodyFacts facts;
    AstNode::Children stack{fn.body_ast.get()};
    while (!stack.empty()) {
        const auto* node = stack.back();
        stack.pop_back();
        if (!node) continue;
        facts.collect(info, *node);
        stack.insert(stack.end(), node->children.rbegin(), node->children.rend());
    }
    info.read_field_names = facts.reads.values();
    info.write_field_names = facts.writes.values();
    return info;
}

EdgeInfoMap extract_edge_info(std::span<const FileNode> files) {
    EdgeInfoMap map;
    for (const auto& file : files) {
        for (const auto& fn : file.functions) {
            if (const auto* saved = std::get_if<FunctionEdgeInfo>(&fn.edge_info))
                map.set(saved->anchor_id, *saved);
            else if (auto info = extract_function_edge_info(fn)) {
                const auto id = info->anchor_id;
                map.set(id, std::move(*info));
            }
        }
    }
    return map;
}
} // namespace anatomia::graph
