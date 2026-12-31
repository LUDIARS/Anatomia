#pragma once

#include "common/types.hpp"
#include "dag/error.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::dag {

// Live nodes use the shared AstNode surface. Their addresses are identities within this tree.
// References and sibling pointers remain valid while a copy of the tree is alive.
class Tree {
public:
    struct NodeInfo {
        std::size_t end_index = 0;
        bool is_missing = false;
        std::optional<std::string> field_name{};
        const AstNode* previous_sibling = nullptr;
        const AstNode* previous_named_sibling = nullptr;
        const AstNode* next_named_sibling = nullptr;
    };

    [[nodiscard]] const AstNode& root_node() const& noexcept [[clang::lifetimebound]];
    // The field is the incoming edge from the parent. Foreign and frozen nodes return nullptr.
    [[nodiscard]] const NodeInfo* node_info(const AstNode& node) const& noexcept
        [[clang::lifetimebound]];

private:
    struct Storage;
    std::shared_ptr<const Storage> storage_;

    explicit Tree(std::shared_ptr<const Storage> storage);
    friend Expected<Tree, DagDiagnostic> parse(std::u16string_view source, Lang lang) noexcept;
};

// Deepest syntax tree handed to the analysis. The walkers recurse per level, so the call stack
// bounds what they can follow. Hand-written code stays below 100.
inline constexpr std::size_t kMaxSyntaxDepth = 500;

// UTF-16LE input. Indices and columns count UTF-16 code units. AstNode text is UTF-8.
// A successful parse owns its data and includes recovery nodes, even for malformed source.
// A tree deeper than kMaxSyntaxDepth is refused with DagError::SyntaxTooDeep.
[[nodiscard]] Expected<Tree, DagDiagnostic> parse(std::u16string_view source, Lang lang) noexcept;

} // namespace anatomia::dag
