#pragma once
#include "map/inverted_index.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
inline constexpr double kDefaultSearchLimit = 8;
// An optional maximum result count and project filter.
struct SearchDomainMapOptions {
    std::optional<double> limit;
    std::optional<std::vector<std::string>> projects;
};

// Score the full corpus, then filter projects and sort rounded scores.
[[nodiscard]] MapResult<std::vector<DomainMapHit>> search_domain_map(
    const DomainMapIndex& index, std::string_view query,
    const SearchDomainMapOptions& options = SearchDomainMapOptions{},
    const Tokenizer& tokenize = supply::tokenize_relevance_text) noexcept;
} // namespace anatomia::map
