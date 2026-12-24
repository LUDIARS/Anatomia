#include "entrypoints/symbols.hpp"

#include "entrypoints/config.hpp"
#include "frameworks/scan_text.hpp"

namespace anatomia::entrypoints {
namespace scan = frameworks::scan;
SymbolIndex::SymbolIndex(std::string_view repo_path, std::span<const FunctionNode> functions) {
    for (const auto& fn : functions) {
        if (!fn.id) continue;
        const auto& range = fn.source_range;
        auto& symbol = all_.emplace_back();
        symbol.anchor = *fn.id;
        symbol.name = fn.name;
        symbol.line = range.start.line;
        symbol.path = scan::relative(repo_path, range.file_path);
        symbol.absolute_path = range.file_path;
        if (fn.enclosing_type && !fn.enclosing_type->empty())
            symbol.enclosing_type = fn.enclosing_type;
    }
    std::stable_sort(all_.begin(), all_.end(), [](const auto& a, const auto& b) {
        const auto path = scan::compare(a.path, b.path);
        if (path != 0) return path < 0;
        if (a.line != b.line) return b.line > a.line;
        const auto name = scan::compare(a.name, b.name);
        return name == 0 ? scan::compare(a.anchor.value, b.anchor.value) < 0 : name < 0;
    });
    for (std::size_t i = 0; i < all_.size(); ++i) {
        const auto& item = all_.at(i);
        by_anchor_[item.anchor.value] = i;
        by_path_[item.path].push_back(i);
        by_name_[item.name].push_back(i);
    }
}
std::span<const IndexedSymbol> SymbolIndex::all() const { return all_; }
const IndexedSymbol* SymbolIndex::get(std::string_view anchor) const {
    const auto it = by_anchor_.find(anchor);
    return it == by_anchor_.end() ? nullptr : &all_.at(it->second);
}
std::vector<const IndexedSymbol*> SymbolIndex::in_file(std::string_view rel_path) const {
    const auto it = by_path_.find(rel_path);
    std::vector<const IndexedSymbol*> out;
    if (it != by_path_.end())
        for (auto i : it->second) out.push_back(&all_.at(i));
    return out;
}
std::vector<const IndexedSymbol*> SymbolIndex::convention_scope(bool include_tests) const {
    std::vector<const IndexedSymbol*> out;
    for (const auto& item : all_)
        if (include_tests || !is_test_path(item.path)) out.push_back(&item);
    return out;
}
const IndexedSymbol* SymbolIndex::resolve(std::string_view name,
                                          std::optional<std::string_view> preferred_path) const {
    const auto it = by_name_.find(name);
    if (it == by_name_.end()) return nullptr;
    if (it->second.size() == 1) return &all_.at(it->second.front());
    const IndexedSymbol* found = nullptr;
    if (preferred_path) {
        for (auto i : it->second) {
            const auto& item = all_.at(i);
            if (item.path != *preferred_path) continue;
            if (found) return nullptr;
            found = &item;
        }
    }
    return found;
}
} // namespace anatomia::entrypoints
