#include "dag/parser.hpp"

#include "tree_links.hpp"

#include <lapilli/text.hpp>

#include <tree_sitter/api.h>

#include <cstdint>
#include <deque>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

extern "C" {
const TSLanguage* tree_sitter_cpp();
const TSLanguage* tree_sitter_c_sharp();
const TSLanguage* tree_sitter_typescript();
const TSLanguage* tree_sitter_tsx();
}

namespace anatomia::dag {
namespace {

struct GrammarView {
    const TSLanguage* language;
    std::string_view name;
};

GrammarView grammar_for(Lang lang) noexcept {
    switch (lang) {
        case Lang::Cpp: return {tree_sitter_cpp(), "cpp"};
        case Lang::CSharp: return {tree_sitter_c_sharp(), "c_sharp"};
        case Lang::TypeScript: return {tree_sitter_typescript(), "typescript"};
        case Lang::Tsx: return {tree_sitter_tsx(), "tsx"};
    }
    return {nullptr, "unknown"};
}

// tree-sitter's offsets and columns are byte counts. JS uses UTF-16 code units.
constexpr std::uint32_t kBytesPerUnit = 2;
AstPoint js_point(TSPoint point) noexcept {
    return {.row = point.row, .column = point.column / kBytesPerUnit};
}

std::string utf16_le(std::u16string_view source) {
    std::string bytes;
    bytes.reserve(source.size() * kBytesPerUnit);
    for (const char16_t unit : source) {
        bytes.push_back(static_cast<char>(unit & 0xffU));
        bytes.push_back(static_cast<char>(unit >> 8U));
    }
    return bytes;
}

void read_node(AstNode& node, Tree::NodeInfo& info, const TSTreeCursor& cursor,
               std::u16string_view source) {
    const auto current = ts_tree_cursor_current_node(&cursor);
    node.type = ts_node_type(current);
    node.is_named = ts_node_is_named(current);
    node.is_extra = ts_node_is_extra(current);
    node.start_index = ts_node_start_byte(current) / kBytesPerUnit;
    node.start_position = js_point(ts_node_start_point(current));
    node.end_position = js_point(ts_node_end_point(current));
    info.end_index = ts_node_end_byte(current) / kBytesPerUnit;
    info.is_missing = ts_node_is_missing(current);
    if (const char* field = ts_tree_cursor_current_field_name(&cursor)) {
        info.field_name = field;
    }
    node.text =
        lapilli::text::to_utf8(source.substr(node.start_index, info.end_index - node.start_index));
}

// Without recursion: does any node sit deeper than `limit` below the root?
bool is_deeper_than(const TSTree& tree, std::size_t limit) {
    const auto root = ts_tree_root_node(&tree);
    if (ts_node_descendant_count(root) <= limit) return false;
    auto raw = ts_tree_cursor_new(root);
    const std::unique_ptr<TSTreeCursor, decltype(&ts_tree_cursor_delete)> cursor{
        &raw, ts_tree_cursor_delete};
    std::size_t depth = 0;
    for (;;) {
        if (ts_tree_cursor_goto_first_child(cursor.get())) {
            if (++depth > limit) return true;
            continue;
        }
        while (!ts_tree_cursor_goto_next_sibling(cursor.get())) {
            if (!ts_tree_cursor_goto_parent(cursor.get())) return false;
            --depth;
        }
    }
}

} // namespace

// The deque keeps node addresses stable. No TSNode, source view or cursor escapes the parse.
struct Tree::Storage {
    std::deque<AstNode> nodes;
    detail::NodeMetadata metadata;

    // Match the Node oracle's cursor order, retaining anonymous, extra and recovery nodes.
    Storage(const TSTree& tree, std::u16string_view source) {
        auto raw = ts_tree_cursor_new(ts_tree_root_node(&tree));
        const std::unique_ptr<TSTreeCursor, decltype(&ts_tree_cursor_delete)> cursor{
            &raw, ts_tree_cursor_delete};
        std::vector<AstNode*> ancestors;
        for (;;) {
            auto& node = nodes.emplace_back();
            auto& info = metadata[&node];
            read_node(node, info, *cursor, source);
            if (!ancestors.empty()) {
                node.parent = ancestors.back();
                ancestors.back()->children.push_back(&node);
            }
            if (ts_tree_cursor_goto_first_child(cursor.get())) {
                ancestors.push_back(&node);
                continue;
            }
            while (!ts_tree_cursor_goto_next_sibling(cursor.get())) {
                if (!ts_tree_cursor_goto_parent(cursor.get())) return;
                detail::index_children(*ancestors.back(), metadata);
                ancestors.pop_back();
            }
        }
    }
};

Tree::Tree(std::shared_ptr<const Storage> storage) : storage_(std::move(storage)) {}

const AstNode& Tree::root_node() const& noexcept { return storage_->nodes.front(); }

const Tree::NodeInfo* Tree::node_info(const AstNode& node) const& noexcept {
    const auto it = storage_->metadata.find(&node);
    return it == storage_->metadata.end() ? nullptr : &it->second;
}

Expected<Tree, DagDiagnostic> parse(std::u16string_view source, Lang lang) noexcept {
    try {
        if (source.size() > std::numeric_limits<std::uint32_t>::max() / kBytesPerUnit) {
            return Unexpected{DagDiagnostic{DagError::InputTooLarge,
                                            "tree-sitter input exceeds 32-bit byte offsets"}};
        }
        const auto length = static_cast<std::uint32_t>(source.size() * kBytesPerUnit);
        const auto grammar = grammar_for(lang);
        const auto failure = [&grammar] {
            return Unexpected{DagDiagnostic{
                DagError::ParserFailure,
                "tree-sitter failed to parse " + std::string{grammar.name} + " source"}};
        };
        const std::unique_ptr<TSParser, decltype(&ts_parser_delete)> parser{ts_parser_new(),
                                                                            ts_parser_delete};
        if (!parser || !grammar.language ||
            !ts_parser_set_language(parser.get(), grammar.language)) {
            return failure();
        }
        const auto bytes = utf16_le(source);
        const std::unique_ptr<TSTree, decltype(&ts_tree_delete)> tree{
            ts_parser_parse_string_encoding(parser.get(), nullptr, bytes.data(), length,
                                            TSInputEncodingUTF16LE),
            ts_tree_delete};
        if (!tree) return failure();
        if (is_deeper_than(*tree, kMaxSyntaxDepth)) {
            return Unexpected{DagDiagnostic{
                DagError::SyntaxTooDeep,
                "syntax is nested deeper than " + std::to_string(kMaxSyntaxDepth) + " levels"}};
        }
        return Tree{std::make_shared<Tree::Storage>(*tree, source)};
    } catch (const std::bad_alloc&) {
        return Unexpected{DagDiagnostic{DagError::ParserFailure, {}}};
    } catch (...) {
        return Unexpected{DagDiagnostic{DagError::ParserFailure, {}}};
    }
}

std::string_view to_string(DagError code) noexcept {
    switch (code) {
        case DagError::InputTooLarge: return "InputTooLarge";
        case DagError::ParserFailure: return "ParserFailure";
        case DagError::SyntaxTooDeep: return "SyntaxTooDeep";
        case DagError::MissingBody: return "MissingBody";
        case DagError::DigestFailed: return "DigestFailed";
        case DagError::MissingAnchor: return "MissingAnchor";
        case DagError::MissingFileHash: return "MissingFileHash";
        case DagError::InvalidHex: return "InvalidHex";
        case DagError::NoFunction: return "NoFunction";
    }
    return "Unknown";
}

} // namespace anatomia::dag
