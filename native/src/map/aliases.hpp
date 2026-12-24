#pragma once
#include "map/types.hpp"
#include "supply/relevance.hpp"

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::map {
// A single tokenizer must be used for both index construction and queries.
using Tokenizer = std::function<std::vector<std::string>(std::string_view)>;
using BigramPair = std::pair<std::string, std::string>;

// Fold width, case and kana, then remove separators from an alias.
[[nodiscard]] MapResult<std::string> normalize_alias(std::string_view text) noexcept;
// Convert the same contiguous katakana range as String.replace in map/aliases.
[[nodiscard]] MapResult<std::string> katakana_to_hiragana(std::string_view text) noexcept;
// Return normalized whole names, parts and adjacent pairs in UTF-16 order.
[[nodiscard]] MapResult<std::vector<std::string>> alias_keys(
    std::span<const std::string> names) noexcept;
// Index native and folded forms once in tokenizer order.
[[nodiscard]] MapResult<std::vector<std::string>> index_tokens(
    std::string_view text, const Tokenizer& tokenize = supply::tokenize_relevance_text) noexcept;
// Discard task boilerplate before extracting query tokens.
[[nodiscard]] MapResult<std::vector<std::string>> query_tokens(
    std::string_view text, const Tokenizer& tokenize = supply::tokenize_relevance_text) noexcept;
// List overlapping Japanese bigrams in order of first occurrence.
[[nodiscard]] MapResult<std::vector<BigramPair>> query_bigram_pairs(std::string_view text) noexcept;
// Extract lower-case segments and words after stripping the final extension.
[[nodiscard]] MapResult<std::vector<std::string>> path_tokens(std::string_view path) noexcept;
} // namespace anatomia::map
