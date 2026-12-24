// Domain: static-anatomy
#include "tree_links.hpp"

namespace anatomia::dag::detail {

// Field keys are grammar labels. Preserve their first-seen order and every repeated child.
void index_children(AstNode& parent, NodeMetadata& metadata) {
    const AstNode* previous = nullptr;
    for (const auto* child : parent.children) {
        auto& info = metadata.at(child);
        info.previous_sibling = previous;
        previous = child;
        if (!parent.named_children.empty()) {
            info.previous_named_sibling = parent.named_children.back();
        }
        if (child->is_named) parent.named_children.push_back(child);
        if (!info.field_name) continue;
        if (auto* existing = parent.fields.get(*info.field_name)) {
            existing->push_back(child);
        } else {
            parent.fields.set(*info.field_name, {child});
        }
    }
    const AstNode* next = nullptr;
    for (auto it = parent.children.rbegin(); it != parent.children.rend(); ++it) {
        metadata.at(*it).next_named_sibling = next;
        if ((*it)->is_named) next = *it;
    }
}

} // namespace anatomia::dag::detail
