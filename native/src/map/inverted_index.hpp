#pragma once
#include "map/aliases.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace anatomia::map {
// A record position and the strongest field containing a token.
struct Posting {
    std::size_t record{};
    int weight{};
};
// Posting and exact alias lists in first-seen order across all projects.
struct DomainMapIndex {
    std::vector<DomainMapRecord> records;
    lapilli::OrderedMap<std::string, std::vector<Posting>> postings;
    lapilli::OrderedMap<std::string, std::vector<std::size_t>> alias_exact;
    std::vector<std::string> projects;
};
// Highest field weight containing a contiguous normalized phrase.
[[nodiscard]] MapResult<int> phrase_weight(const DomainMapRecord& record,
                                           std::string_view phrase) noexcept;
// Index all projects and records in the supplied order.
[[nodiscard]] MapResult<DomainMapIndex> build_domain_map_index(
    std::span<const ProjectDomainMap> maps,
    const Tokenizer& tokenize = supply::tokenize_relevance_text) noexcept;
} // namespace anatomia::map
