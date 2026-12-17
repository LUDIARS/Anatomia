#pragma once
#include "source.hpp"

#include <limits>
#include <memory>
#include <openssl/asn1.h>
#include <tree_sitter/api.h>
#include <utility>

namespace anatomia::dag::detail {
using Parser = std::unique_ptr<TSParser, decltype(&ts_parser_delete)>;
using Tree = std::unique_ptr<TSTree, decltype(&ts_tree_delete)>;

inline bool valid_utf8(std::string_view bytes) {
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

inline std::expected<Tree, SourceError> parse_tree(
    std::string_view source, std::string_view location, const TSLanguage* language) {
    constexpr auto max_bytes = static_cast<std::size_t>(std::numeric_limits<int>::max());
    if (source.size() > max_bytes || location.size() > max_bytes) return std::unexpected(SourceError::size);
    if (!valid_utf8(source) || !valid_utf8(location)) return std::unexpected(SourceError::encoding);
    Parser parser{ts_parser_new(), ts_parser_delete};
    if (!parser || !language || ts_language_abi_version(language) != 14 ||
        !ts_parser_set_language(parser.get(), language)) return std::unexpected(SourceError::parser);
    Tree tree{ts_parser_parse_string(parser.get(), nullptr, source.empty() ? "" : source.data(),
                                     static_cast<uint32_t>(source.size())), ts_tree_delete};
    if (!tree) return std::unexpected(SourceError::parser);
    const auto root = ts_tree_root_node(tree.get());
    if (ts_node_has_error(root)) return std::unexpected(SourceError::syntax);
    return tree;
}
}
