#pragma once
#include "card.hpp"
#include <optional>
#include <span>

namespace anatomia::cache {
struct Match {
    std::string domain;
    double similarity;
    bool blocked() const { return similarity >= 0.85; }
};
// A missing result means unavailable, including any incomplete domain set.
[[nodiscard]] std::optional<Match> duplication(std::string_view changed,
    std::span<const CardQuery> domains, std::string_view embed_model, const CardStore&);
}
