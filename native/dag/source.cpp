#include "source.hpp"

#include <limits>
#include <memory>
#include <openssl/asn1.h>
#include <tree_sitter/api.h>
#include <utility>

extern "C" const TSLanguage* tree_sitter_cpp();

namespace anatomia::dag {
namespace {
using Parser = std::unique_ptr<TSParser, decltype(&ts_parser_delete)>;
using Tree = std::unique_ptr<TSTree, decltype(&ts_tree_delete)>;

bool valid_utf8(std::string_view bytes) {
    while (!bytes.empty()) {
        unsigned long code{};
        const auto data = reinterpret_cast<const unsigned char*>(bytes.data());
        const int n = UTF8_getc(data, static_cast<int>(bytes.size()), &code);
        if (n <= 0 || code == 0 || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) {
            return false;
        }
        bytes.remove_prefix(n);
    }
    return true;
}

std::string text(TSNode node, std::string_view source) {
    const auto start = ts_node_start_byte(node);
    return std::string{source.substr(start, ts_node_end_byte(node) - start)};
}

// Same preorder as extractFunctions. Only definitions with a body participate.
std::expected<void, SourceError> collect(TSNode node, unsigned depth, std::vector<TSNode>& found) {
    constexpr unsigned max_depth = 128;
    if (depth > max_depth) return std::unexpected(SourceError::depth);
    if (std::string_view{ts_node_type(node)} == "function_definition") {
        const auto body = ts_node_child_by_field_name(node, "body", 4);
        if (!ts_node_is_null(body)) found.push_back(node);
    }
    const auto count = ts_node_child_count(node);
    for (uint32_t i = 0; i < count; ++i) {
        auto ok = collect(ts_node_child(node, i), depth + 1, found);
        if (!ok) return ok;
    }
    return {};
}

AstNode project(TSNode node, std::string_view source) {
    AstNode result{ts_node_type(node), ts_node_is_named(node), ts_node_is_extra(node), {}, {}};
    const auto count = ts_node_child_count(node);
    if (count == 0 || result.type == "string_literal") {
        result.text = text(node, source);
    } else {
        if (result.type == "qualified_identifier") result.text = text(node, source);
        result.children.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            result.children.push_back(project(ts_node_child(node, i), source));
        }
    }
    return result;
}

std::expected<NormalizedFunction, SourceError>
normalize_definition(TSNode definition, std::string_view source) {
    const auto parent = ts_node_parent(definition);
    if (ts_node_is_null(parent)) return std::unexpected(SourceError::unsupported);
    std::vector<Ancestor> ancestors;
    for (auto n = ts_node_parent(parent); !ts_node_is_null(n); n = ts_node_parent(n)) {
        Ancestor item{ts_node_type(n), {}, {}};
        const auto name = ts_node_child_by_field_name(n, "name", 4);
        if (!ts_node_is_null(name)) {
            item.name_kind = ts_node_type(name);
            item.name = text(name, source);
        }
        ancestors.push_back(std::move(item));
    }
    const auto owner = project(definition, source);
    auto normalized = normalize_function({"cpp", cpp_native_sha256, false,
                                          ts_node_type(parent), &owner, ancestors});
    if (!normalized) {
        return std::unexpected(normalized.error() == NormalizeError::depth ?
                               SourceError::depth : SourceError::unsupported);
    }
    return std::move(*normalized);
}

std::expected<TranslationUnit, SourceError>
parse(std::string_view source, std::string_view location, bool single) {
    constexpr auto max_bytes = static_cast<std::size_t>(std::numeric_limits<int>::max());
    if (source.size() > max_bytes || location.size() > max_bytes) return std::unexpected(SourceError::size);
    if (!valid_utf8(source) || !valid_utf8(location)) return std::unexpected(SourceError::encoding);
    Parser parser{ts_parser_new(), ts_parser_delete};
    const auto* language = tree_sitter_cpp();
    if (!parser || !language || ts_language_abi_version(language) != 14 ||
        !ts_parser_set_language(parser.get(), language)) return std::unexpected(SourceError::parser);
    Tree tree{ts_parser_parse_string(parser.get(), nullptr, source.empty() ? "" : source.data(),
                                     static_cast<uint32_t>(source.size())), ts_tree_delete};
    if (!tree) return std::unexpected(SourceError::parser);
    const auto root = ts_tree_root_node(tree.get());
    if (ts_node_has_error(root)) return std::unexpected(SourceError::syntax);
    std::vector<TSNode> definitions;
    auto ok = collect(root, 1, definitions);
    if (!ok) return std::unexpected(ok.error());
    if (single && definitions.size() > 1) return std::unexpected(SourceError::multiple);
    TranslationUnit functions;
    functions.reserve(definitions.size());
    for (const auto definition : definitions) {
        auto result = normalize_definition(definition, source);
        if (!result) return std::unexpected(result.error());
        auto ids = make_anchors(result->body, result->signature, location);
        if (!ids) return std::unexpected(SourceError::digest);
        functions.push_back({std::move(*result), std::move(*ids), ts_node_start_point(definition).row});
    }
    return functions;
}
}

std::expected<TranslationUnit, SourceError>
anchor_unit(std::string_view source, std::string_view location) {
    return parse(source, location, false);
}

std::expected<SourceAnchor, SourceError>
anchor_source(std::string_view source, std::string_view location) {
    auto unit = parse(source, location, true);
    if (!unit) return std::unexpected(unit.error());
    if (unit->empty()) return std::unexpected(SourceError::no_body);
    return std::move(unit->front());
}
}
