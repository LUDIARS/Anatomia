#pragma once

#include "supply/plan/collect.hpp"

#include <lapilli/ordered.hpp>

#include <set>
#include <string>
#include <vector>

namespace anatomia::supply {

// Responsibility and type names used to search for existing implementations.
struct DuplicateQuery {
    std::string responsibility;
    std::vector<std::string> needed_types;
};

// The type, function and file names of one repository, split into relevance tokens. Build it once
// for a plan: this is the costly half of the search and depends only on the analysis.
class SymbolIndex {
public:
    explicit SymbolIndex(const PlanRepo& repo);

private:
    struct Entry {
        std::string name;
        std::string path;
        std::set<std::string> tokens;
    };
    void add(const std::string& name, const std::string& path);

    std::vector<Entry> entries_;
    friend std::vector<PlanDuplicate> find_duplicates(
        const SymbolIndex& symbols, const DuplicateQuery& query,
        const lapilli::OrderedSet<std::string>& own_files);
};

// Rank possible duplicates outside the target domain's own files.
[[nodiscard]] std::vector<PlanDuplicate> find_duplicates(
    const SymbolIndex& symbols, const DuplicateQuery& query,
    const lapilli::OrderedSet<std::string>& own_files);
[[nodiscard]] std::vector<PlanDuplicate> find_duplicates(
    const PlanRepo& repo, const DuplicateQuery& query,
    const lapilli::OrderedSet<std::string>& own_files);

} // namespace anatomia::supply
