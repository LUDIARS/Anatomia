// Domain: static-anatomy
#pragma once

#include "common/types.hpp"
#include "entrypoints/types.hpp"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::entrypoints {

// A repository symbol with absolute location and optional enclosing type.
struct IndexedSymbol : EntryPointSymbol {
    std::string absolute_path;
    std::optional<std::string> enclosing_type;
};

// Own symbols and resolve names without guessing between ambiguous matches.
class SymbolIndex {
public:
    // Index a snapshot of the functions relative to the repository root.
    SymbolIndex(std::string_view repo_path, std::span<const FunctionNode> functions);

    // Results borrow this immutable index. The caller keeps the index alive.
    [[nodiscard]] std::span<const IndexedSymbol> all() const [[clang::lifetimebound]];
    [[nodiscard]] const IndexedSymbol* get(std::string_view anchor) const [[clang::lifetimebound]];
    // Borrow the symbols declared in one repository-relative file.
    [[nodiscard]] std::vector<const IndexedSymbol*> in_file(std::string_view rel_path) const;
    // Select symbols eligible for convention detection under the test policy.
    [[nodiscard]] std::vector<const IndexedSymbol*> convention_scope(bool include_tests) const;
    [[nodiscard]] const IndexedSymbol* resolve(
        std::string_view name, std::optional<std::string_view> preferred_path = std::nullopt) const
        [[clang::lifetimebound]];

private:
    // Indices remain valid when the index is copied. Only all_ determines iteration order.
    std::vector<IndexedSymbol> all_;
    std::map<std::string, std::size_t, std::less<>> by_anchor_;
    std::map<std::string, std::vector<std::size_t>, std::less<>> by_path_;
    std::map<std::string, std::vector<std::size_t>, std::less<>> by_name_;
};

} // namespace anatomia::entrypoints
