// Domain: static-anatomy
#include "dag_cases.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/json.hpp>

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <vector>

namespace anatomia::dag {
namespace {
using lapilli::json::stringify;
using std::to_string;

// projection.mjs compares every named and anonymous child. A string literal
// is opaque, even if the grammar splits it into smaller tokens.
std::string project(const AstNode& root) {
    std::string result;
    AstNode::Children pending{&root};
    while (!pending.empty()) {
        const auto* node = pending.back();
        pending.pop_back();
        const auto count = node->type == "string_literal" ? 0U : node->child_count();
        result += " " + node->type + " " + to_string(node->is_named) + " " +
                  to_string(node->is_extra) + " " + stringify(count == 0 ? node->text : "") + " " +
                  to_string(count);
        if (count) pending.insert(pending.end(), node->children.rbegin(), node->children.rend());
    }
    return result;
}

// Follow shallow parents above the frozen owner and preserve their name fields.
std::string ancestors(const AstNode* owner) {
    if (!owner || !owner->parent) return {};
    std::string rows;
    std::size_t count = 0;
    for (const auto* node = owner->parent->parent; node; node = node->parent) {
        ++count;
        const auto* name = node->child_for_field_name("name");
        rows += " " + node->type + " " + (name ? name->type : "-") + " " +
                stringify(name ? name->text : "");
    }
    return count ? " " + to_string(count) + rows : "";
}

std::string decode_hex(const std::string& hex) {
    if (hex == "-") return {};
    auto bytes = lapilli::crypto::from_hex(hex);
    LAPILLI_CHECK(bytes.has_value());
    return *bytes;
}

std::string position(const AstNode* body) {
    if (!body) return "-1 -1";
    return to_string(body->start_position.row) + " " + to_string(body->start_position.column);
}

// Include body coordinates or the owner and lexical scope according to the Node suite.
std::string projection(const std::string& key, const std::string& policy, const FileNode& file,
                       bool error, bool signature) {
    const auto* fn = file.functions.empty() ? nullptr : &file.functions.front();
    const auto* body = fn ? fn->body_ast.get() : nullptr;
    const auto* owner = body ? body->parent : nullptr;
    const auto shape = stringify(fn ? fn->signature_shape.value() : "");
    const auto normalized = stringify(body ? normalize(*body) : "");
    const auto id = stringify(fn ? fn->id.value().value : "");
    if (signature) {
        LAPILLI_CHECK_EQ(file.functions.size(), policy == "no_body" ? 0U : 1U);
        return key + " " + policy + " " + to_string(error) + " " +
               (owner && owner->parent ? owner->parent->type : "-") + " " + shape + " " +
               normalized + " " + id + (owner ? project(*owner) : "") + ancestors(owner);
    }
    auto output = key + " " + to_string(error) + " " + to_string(body != nullptr) + " " + policy +
                  " " + position(body) + " " + normalized + " " + shape + " " + id;
    if (body) {
        LAPILLI_CHECK(owner);
        const auto params = owner->descendants_of_type("parameter_list");
        LAPILLI_CHECK(!params.empty());
        output += project(*params.front()) + project(*body);
    }
    return output;
}

constexpr auto kProjection = "C++ Node body and signature projections with ancestry";
LAPILLI_TEST(kProjection) {
    for (const std::string suite : {"normalize", "signature"}) {
        std::istringstream input{cases::read(suite + ".sources")};
        std::istringstream golden{cases::read(suite + ".golden")};
        std::string line;
        LAPILLI_CHECK(std::getline(golden, line) && line.size() == 64); // WASM pin checked by Node
        std::size_t count = 0;
        std::string key;
        std::string hex;
        while (input >> key >> hex) {
            ++count;
            LAPILLI_CHECK(std::getline(golden, line));
            std::istringstream header{line};
            std::string expected_key;
            std::string policy;
            LAPILLI_CHECK(header >> expected_key);
            LAPILLI_CHECK_EQ(expected_key, key);
            const bool signature = suite == "signature";
            if (!signature) {
                int syntax = 0;
                int body = 0;
                LAPILLI_CHECK(header >> syntax >> body);
            }
            LAPILLI_CHECK(header >> policy);
            bool error = false;
            const auto file = cases::analyze("sample.cpp", decode_hex(hex), {}, &error);
            cases::equal(suite + " " + key, projection(key, policy, file, error, signature), line);
        }
        LAPILLI_CHECK(input.eof() && !std::getline(golden, line));
        LAPILLI_CHECK(count >= (suite == "normalize" ? 46U : 54U));
    }
}

std::string qualified(const FunctionNode& fn) {
    const auto& shape = fn.signature_shape.value();
    constexpr std::string_view kPrefix = "(sig (scope ";
    LAPILLI_CHECK(shape.starts_with(kPrefix));
    const auto scope = shape.substr(kPrefix.size(), shape.find(')') - kPrefix.size());
    return scope.empty() ? fn.name : scope + "::" + fn.name;
}

void check_query(const std::string& line, const FileNode& file) {
    std::istringstream row{line};
    std::string query;
    std::size_t hits = 0;
    LAPILLI_CHECK(row >> std::quoted(query) >> hits);
    std::string id;
    for (std::size_t i = 0; i < hits; ++i) {
        LAPILLI_CHECK(row >> id);
        LAPILLI_CHECK(std::ranges::any_of(
            file.functions, [&](const FunctionNode& fn) { return id == fn.id->value; }));
    }
    std::size_t scoped = 0;
    std::size_t found = 0;
    LAPILLI_CHECK(row >> scoped);
    for (const auto& fn : file.functions) {
        if (qualified(fn) != query) continue;
        LAPILLI_CHECK(row >> id);
        LAPILLI_CHECK_EQ(id, fn.id->value);
        ++found;
    }
    LAPILLI_CHECK_EQ(found, scoped);
    LAPILLI_CHECK(!(row >> id));
}

constexpr auto kUnits = "C++ units with qualified functions, overloads and syntax recovery";
LAPILLI_TEST(kUnits) {
    std::istringstream input{cases::read("unit.golden")};
    std::size_t count = 0;
    for (std::string line; std::getline(input, line);) {
        ++count;
        std::istringstream header{line};
        std::string key;
        std::string policy;
        std::string hex;
        std::size_t functions = 0;
        std::size_t queries = 0;
        LAPILLI_CHECK(header >> key >> policy >> hex >> functions >> queries);
        bool error = false;
        const auto file = cases::analyze("sample.cpp", decode_hex(hex), {}, &error);
        LAPILLI_CHECK_EQ(error, policy == "syntax");
        LAPILLI_CHECK_EQ(functions, file.functions.size());
        for (const auto& fn : file.functions) {
            LAPILLI_CHECK(std::getline(input, line));
            cases::equal(key,
                         stringify(fn.name) + " " + stringify(qualified(fn)) + " " +
                             to_string(fn.source_range.start.line) + " " +
                             stringify(fn.signature_shape.value()) + " " +
                             stringify(normalize(*fn.body_ast)) + " " + fn.id->value,
                         line);
        }
        for (std::size_t i = 0; i < queries; ++i) {
            LAPILLI_CHECK(std::getline(input, line));
            check_query(line, file);
        }
    }
    LAPILLI_CHECK(count >= 11);
}
} // namespace
} // namespace anatomia::dag
