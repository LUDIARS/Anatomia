#pragma once

#include "domains/core/card.hpp"
#include "web_cache/types.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::web_cache {

// Candidates handed to the second completion, and results returned to the panel.
inline constexpr std::size_t kPrefilterLimit = 60;
inline constexpr std::size_t kSearchResultLimit = 25;

// Rank the corpus entries by the keywords they hold, where a hit in the title weighs more. Without
// kinds every kind takes part. The result borrows the entries.
[[nodiscard]] std::vector<const Json*> prefilter(const Json& entries,
                                                 std::span<const std::string> keywords,
                                                 std::span<const std::string> kinds = {},
                                                 std::size_t limit = kPrefilterLimit);

// Two completions: one reads the query, one ranks the candidates and explains each hit. A useless
// completion falls back to the keyword ranking. The caller refuses a stub model beforehand, so a
// missing configuration never degrades to a keyword search. corpus is the prepared view.
[[nodiscard]] Json search_corpus(const Json& corpus, std::string_view query,
                                 const domains::LLMClient& llm);

} // namespace anatomia::web_cache
