#pragma once
#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {
// Matches domains/card.ts. No fallback across prompts or models.
inline constexpr std::string_view card_prompt_version = "2";
struct CardQuery {
    std::string domain;
    std::vector<std::string> anchors;
    std::string model = "default";
};

enum class CardError { invalid_query, digest_failed, miss, unsupported_record };
using CardBytes = std::expected<std::string,CardError>;
using CardStore = std::function<CardBytes(std::string_view key)>;

[[nodiscard]] CardBytes card_key(const CardQuery&);
// Only returns the original bytes of a fully checked Node file-store record.
// Misses and unsupported records cannot stand in for a generated card.
struct CheckedCard {
    std::string bytes;
    std::string embedding_text; // summary followed by each rule, joined by LF
};
[[nodiscard]] std::expected<CheckedCard,CardError> read_checked_card(const CardQuery&, const CardStore&);
[[nodiscard]] CardBytes read_card(const CardQuery&, const CardStore&);
}
