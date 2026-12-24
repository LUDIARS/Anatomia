// Domain: static-anatomy
#pragma once

#include "dag/extract.hpp"
#include "dag/hash.hpp"
#include "dag/merkle.hpp"
#include "dag/normalize.hpp"

#include <lapilli/test/check.hpp>
#include <lapilli/text.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

namespace anatomia::dag::cases {

// Read the fixture byte for byte, including carriage returns and NUL.
inline std::string read(const std::filesystem::path& path) {
    std::ifstream input{path, std::ios::binary};
    if (!input) throw lapilli::test::Failure("Cannot read " + path.generic_string());
    const std::string result{std::istreambuf_iterator<char>{input},
                             std::istreambuf_iterator<char>{}};
    LAPILLI_CHECK(!input.bad());
    return result;
}

// Match the Node language selection for the reference inputs.
inline Lang language(std::string_view path) {
    const auto dot = path.find_last_of('.');
    if (dot == std::string_view::npos) return Lang::Cpp;
    const auto ext = lapilli::text::ascii_lower(path.substr(dot + 1));
    if (ext == "cs") return Lang::CSharp;
    if (ext == "jsx" || ext == "tsx") return Lang::Tsx;
    if (ext == "ts" || ext == "js" || ext == "mjs" || ext == "cjs" || ext == "cts" || ext == "mts")
        return Lang::TypeScript;
    return Lang::Cpp;
}

// Keep absolute positions for the caller and use repository-relative paths for hashing.
inline FileNode analyze(std::string_view path, std::string_view source,
                        std::string_view display_path = std::string_view{},
                        bool* recovered = nullptr) {
    if (display_path.empty()) display_path = path;
    auto tree = parse(lapilli::text::to_utf16(source), language(path));
    LAPILLI_CHECK(tree.has_value());
    if (recovered) {
        *recovered = false;
        AstNode::Children stack{&tree->root_node()};
        while (!stack.empty()) {
            const auto* node = stack.back();
            stack.pop_back();
            if (node->type == "ERROR" || tree->node_info(*node)->is_missing) {
                *recovered = true;
                break;
            }
            stack.insert(stack.end(), node->children.begin(), node->children.end());
        }
    }
    auto functions = extract_functions(*tree, display_path);
    for (auto& fn : functions) {
        LAPILLI_CHECK(!fn.id && fn.body_ast);
        const auto id = assign_anchor_id(fn, normalize(*fn.body_ast), path);
        LAPILLI_CHECK(id && *id == *fn.id);
    }
    auto file = build_file_node(display_path, std::move(functions),
                                extract_type_decls(*tree, display_path));
    LAPILLI_CHECK(file.has_value());
    return std::move(*file);
}

// Show the first mismatched record with its input label.
inline void equal(const std::string& key, const std::string& actual, const std::string& expected) {
    if (actual != expected) {
        throw lapilli::test::Failure(key + "\nexpected: " + expected + "\nactual: " + actual);
    }
}
} // namespace anatomia::dag::cases
