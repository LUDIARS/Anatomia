// @spec feature: context 供給（ContextBundle / landing / impact）
#include "supply/relevance.hpp"

#include "common/js/text.hpp"
#include "frameworks/scan_text.hpp"
#include "supply/katakana_latin.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <unordered_set>
#include <utility>

namespace anatomia::supply {
namespace {
constexpr double kDefaultTopClauses = 12;
constexpr double kDefaultTopExemplars = 5;

using TokenSet = std::unordered_set<std::string>;

bool latin(char16_t unit) {
    return (unit >= u'a' && unit <= u'z') || (unit >= u'0' && unit <= u'9') || unit == u'_';
}

bool japanese(char16_t unit) {
    return (unit >= 0x3040 && unit <= 0x30ff) || (unit >= 0x3400 && unit <= 0x9fff);
}

// Separate camelCase words, then lowercase.
std::u16string normalize(std::string_view text) {
    std::string split;
    split.reserve(text.size());
    char previous = 0;
    for (const char ch : text) {
        const bool lower =
            (previous >= 'a' && previous <= 'z') || (previous >= '0' && previous <= '9');
        if (lower && ch >= 'A' && ch <= 'Z') split += ' ';
        split += ch;
        previous = ch;
    }
    split = lapilli::text::sanitize_utf8(split);
    const auto lowered = js::to_lower(split);
    return lapilli::text::to_utf16(lowered ? *lowered : lapilli::text::ascii_lower(split));
}

TokenSet token_set(std::string_view text) {
    auto tokens = tokenize_relevance_text(text);
    return {std::make_move_iterator(tokens.begin()), std::make_move_iterator(tokens.end())};
}

// The share of the task's vocabulary that the candidate covers.
double coverage(const TokenSet& task, std::string_view candidate) {
    if (task.empty()) return 0;
    const auto tokens = token_set(candidate);
    const auto matches =
        std::ranges::count_if(task, [&](const auto& token) { return tokens.contains(token); });
    return static_cast<double>(matches) / static_cast<double>(task.size());
}

// Array#slice(0, end) with a JS number as the end.
std::size_t slice_end(double end, std::size_t size) {
    if (std::isnan(end)) return 0;
    const auto length = static_cast<double>(size);
    const auto whole = std::trunc(end);
    return static_cast<std::size_t>(whole < 0 ? std::max(length + whole, 0.0)
                                              : std::min(whole, length));
}

template <class T>
struct Scored {
    const T* item;
    double score;
    std::string key;
};

// Higher scores first, then the locale order of the key. Equal keys keep the input order.
template <class T>
void rank(std::vector<Scored<T>>& entries) {
    std::ranges::stable_sort(entries, [](const auto& left, const auto& right) {
        if (left.score != right.score) return left.score > right.score;
        return frameworks::scan::compare(left.key, right.key) < 0;
    });
}

std::string location_key(const FunctionNode& function) {
    const auto& range = function.source_range;
    return range.file_path + ":" + std::to_string(range.start.line) + ":" + function.name + ":" +
           (function.id ? function.id->value : std::string{});
}
} // namespace

std::vector<SpecClause> rank_spec_clauses(std::string_view task,
                                          std::span<const SpecClause> clauses,
                                          const RelevanceOptions& opts) {
    const auto wanted = token_set(task);
    std::vector<Scored<SpecClause>> ranked;
    ranked.reserve(clauses.size());
    for (const auto& clause : clauses)
        ranked.push_back(
            {&clause, coverage(wanted, clause.heading + " " + clause.text), clause.id});
    rank(ranked);
    ranked.resize(slice_end(opts.top_clauses.value_or(kDefaultTopClauses), ranked.size()));
    std::vector<SpecClause> result;
    result.reserve(ranked.size());
    for (const auto& entry : ranked) result.push_back(*entry.item);
    return result;
}

std::vector<FunctionNode> rank_exemplars(std::string_view task,
                                         std::span<const FunctionNode> functions,
                                         const RelevanceOptions& opts) {
    const auto wanted = token_set(task);
    const auto limit = opts.top_exemplars.value_or(kDefaultTopExemplars);
    std::vector<const FunctionNode*> candidates;
    std::vector<Scored<FunctionNode>> hits;
    for (const auto& function : functions) {
        if (!function.id) continue;
        candidates.push_back(&function);
        const auto score = coverage(wanted, function.name + " " + function.signature);
        if (score > 0) hits.push_back({&function, score, location_key(function)});
    }
    std::vector<FunctionNode> result;
    // Without any overlap, offer the first functions of the analysis instead.
    const auto selected = slice_end(limit, hits.size());
    if (selected == 0) {
        candidates.resize(slice_end(limit, candidates.size()));
        for (const auto* function : candidates) result.push_back(*function);
        return result;
    }
    rank(hits);
    hits.resize(selected);
    for (const auto& entry : hits) result.push_back(*entry.item);
    return result;
}

std::vector<std::string> tokenize_relevance_text(std::string_view text) {
    const auto units = normalize(text);
    std::vector<std::string> tokens;
    const auto push = [&](std::size_t start, std::size_t length) {
        tokens.push_back(lapilli::text::to_utf8(std::u16string_view{units}.substr(start, length)));
    };
    for (std::size_t at = 0; at < units.size();) {
        const auto start = at;
        if (latin(units.at(at))) {
            while (at < units.size() && latin(units.at(at))) ++at;
            push(start, at - start);
        } else if (japanese(units.at(at))) {
            while (at < units.size() && japanese(units.at(at))) ++at;
            push(start, at - start);
            // Japanese has no spaces. Bigrams are the smallest units that still carry meaning.
            if (at - start > 2)
                for (auto i = start; i + 1 < at; ++i) push(i, 2);
            const auto word =
                lapilli::text::to_utf8(std::u16string_view{units}.substr(start, at - start));
            std::ranges::move(latin_tokens_for_katakana(word), std::back_inserter(tokens));
        } else {
            ++at;
        }
    }
    return tokens;
}
} // namespace anatomia::supply
