// Domain: static-anatomy
#include "freeze.hpp"

#include <algorithm>
#include <deque>
#include <unordered_map>
#include <utility>

namespace anatomia::dag {
namespace {
using Arena = std::deque<AstNode>;

AstNode& copy_node(Arena& arena, const AstNode& live, bool shallow = false) {
    auto& node = arena.emplace_back();
    node.type = live.type;
    if (!shallow) node.text = live.text;
    node.start_index = live.start_index;
    node.start_position = live.start_position;
    node.end_position = live.end_position;
    node.is_named = live.is_named;
    node.is_extra = live.is_extra;
    return node;
}

// A scope above the function retains only its name, never its other declarations or body.
AstNode& copy_scope(Arena& arena, const AstNode& live) {
    auto& scope = copy_node(arena, live, true);
    if (const auto* name = live.child_for_field_name("name")) {
        auto& copy = copy_node(arena, *name);
        copy.parent = &scope;
        scope.children.push_back(&copy);
        if (copy.is_named) scope.named_children.push_back(&copy);
        scope.fields.set("name", {&copy});
    }
    return scope;
}
using Copies = std::unordered_map<const AstNode*, AstNode*>;

// Copy each child once before linking the field indexes to its new address.
void copy_children(Arena& arena, const AstNode* live, Copies& copies, AstNode::Children& stack) {
    auto& node = *copies.at(live);
    node.children.reserve(live->children.size());
    for (const auto* child : live->children) {
        if (!child) {
            node.children.push_back(nullptr);
            continue;
        }
        auto& copy = copy_node(arena, *child);
        copy.parent = &node;
        node.children.push_back(&copy);
        if (copy.is_named) node.named_children.push_back(&copy);
        copies.emplace(child, &copy);
        stack.push_back(child);
    }
    for (const auto& [field, targets] : live->fields) {
        AstNode::Children values;
        for (const auto* target : targets) {
            if (target) values.push_back(copies.at(target));
        }
        node.fields.set(field, std::move(values));
    }
}
} // namespace

std::shared_ptr<const AstNode> freeze_body(const AstNode& live_body) {
    auto arena = std::make_shared<Arena>();
    const auto* root = live_body.parent;
    if (!root || std::ranges::find(root->children, &live_body) == root->children.end()) {
        root = &live_body;
    }
    auto& fn = copy_node(*arena, *root);
    Copies copies{{root, &fn}};
    AstNode::Children stack{root};
    while (!stack.empty()) {
        const auto* live = stack.back();
        stack.pop_back();
        copy_children(*arena, live, copies, stack);
    }
    // If the incoming edge is absent, the detached body is its own root.
    if (root == &live_body) return std::shared_ptr<const AstNode>{std::move(arena), &fn};
    auto* child = &fn;
    for (auto* scope = root->parent; scope; scope = scope->parent) {
        auto& parent = copy_scope(*arena, *scope);
        child->parent = &parent;
        child = &parent;
    }
    return std::shared_ptr<const AstNode>{std::move(arena), copies.at(&live_body)};
}

} // namespace anatomia::dag
