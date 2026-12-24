#include "map/search.hpp"

#include "map/detail.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace anatomia::map {
namespace {
struct Score {
    double value{};
    std::set<std::string, detail::Utf16Less> matched;
};
using Scores = lapilli::OrderedMap<std::size_t, Score>;
constexpr double kMinScore = 0.3;
constexpr double kAliasWeight = 12;
constexpr std::size_t kMinAliasLength = 3;

double idf(std::size_t hits, std::size_t total) {
    return std::log(1.0 + static_cast<double>(total) /
                              static_cast<double>(std::max(hits, std::size_t{1})));
}
void bump(Scores& scores, std::size_t record, double amount, const std::string& matched) {
    if (auto* entry = scores.get(record)) {
        entry->value += amount;
        entry->matched.insert(matched);
    } else {
        scores.set(record, {amount, {matched}});
    }
}
void score_aliases(const DomainMapIndex& index, const std::string& query, Scores& scores) {
    const auto normalized = detail::require(normalize_alias(query));
    for (const auto& [key, records] : index.alias_exact) {
        const auto& alias = key.text;
        const auto length = lapilli::text::js_length(alias);
        if (length < kMinAliasLength || normalized.find(alias) == std::string::npos) continue;
        for (const auto record : records)
            bump(scores, record, kAliasWeight * static_cast<double>(length), alias);
    }
}
void score_tokens(const DomainMapIndex& index, const std::vector<std::string>& tokens, double share,
                  Scores& scores) {
    for (const auto& token : tokens) {
        const auto* postings = index.postings.get({token});
        if (!postings) continue;
        const auto rarity = idf(postings->size(), index.records.size());
        for (const auto& posting : *postings)
            bump(scores, posting.record, posting.weight * rarity * share, token);
    }
}
void score_pair(const DomainMapIndex& index, const std::vector<Posting>& left,
                const std::vector<Posting>& right, const BigramPair& pair, double share,
                Scores& scores) {
    const auto total = index.records.size();
    const double rarity = std::min(idf(left.size(), total), idf(right.size(), total));
    const auto phrase = pair.first + lapilli::text::js_slice(pair.second, 1);
    // Posting lists are appended in record order. A shared record alone
    // is insufficient: both bigrams must occur together in one field.
    auto other = right.begin();
    for (const auto& posting : left) {
        while (other != right.end() && (other->record) < posting.record) ++other;
        if (other == right.end()) break;
        if (other->record != posting.record) continue;
        const auto field = detail::require(phrase_weight(index.records.at(posting.record), phrase));
        if (!field) continue;
        const auto weight = std::min({posting.weight, other->weight, field});
        bump(scores, posting.record, weight * rarity * share, phrase);
    }
}
void score_phrases(const DomainMapIndex& index, const std::string& query, double share,
                   Scores& scores) {
    for (const auto& pair : detail::require(query_bigram_pairs(query))) {
        const auto* left = index.postings.get({pair.first});
        const auto* right = index.postings.get({pair.second});
        if (!left || !right) continue;
        score_pair(index, *left, *right, pair, share, scores);
    }
}
bool by_score(const DomainMapHit& a, const DomainMapHit& b) {
    if (a.score != b.score) return a.score > b.score;
    if (a.kind != b.kind) return (a.kind) < b.kind;
    const int project = detail::text_value(js::locale_compare(a.project, b.project));
    if (project != 0) return project < 0;
    return detail::text_value(js::locale_compare(a.name, b.name)) < 0;
}
std::vector<DomainMapHit> rank(const DomainMapIndex& index, const Scores& scores,
                               const SearchDomainMapOptions& options, double limit) {
    std::vector<DomainMapHit> hits;
    for (const auto& [at, entry] : scores) {
        const auto& record = index.records.at(at);
        if (options.projects && !options.projects->empty() &&
            std::ranges::find(*options.projects, record.project) == options.projects->end())
            continue;
        if ((entry.value) < kMinScore) continue;
        hits.push_back({record,
                        lapilli::js_math::js_round(entry.value * 1000.0) / 1000.0,
                        {entry.matched.begin(), entry.matched.end()}});
    }
    std::stable_sort(hits.begin(), hits.end(), by_score);
    if (limit < static_cast<double>(hits.size())) hits.resize(static_cast<std::size_t>(limit));
    return hits;
}
} // namespace

MapResult<std::vector<DomainMapHit>> search_domain_map(const DomainMapIndex& index,
                                                       std::string_view query,
                                                       const SearchDomainMapOptions& options,
                                                       const Tokenizer& tokenize) noexcept {
    return detail::checked([&] {
        const auto trimmed = lapilli::text::js_trim(query);
        const auto limit = std::trunc(options.limit.value_or(kDefaultSearchLimit));
        if (trimmed.empty() || index.records.empty() || !std::isfinite(limit) || limit <= 0)
            return std::vector<DomainMapHit>{};
        Scores scores;
        score_aliases(index, trimmed, scores);
        const auto tokens = detail::require(query_tokens(trimmed, tokenize));
        if (!tokens.empty()) {
            const auto share = 1.0 / static_cast<double>(tokens.size());
            score_tokens(index, tokens, share, scores);
            score_phrases(index, trimmed, share, scores);
        }
        return rank(index, scores, options, limit);
    });
}
} // namespace anatomia::map
