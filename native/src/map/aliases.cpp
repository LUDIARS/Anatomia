#include "map/aliases.hpp"

#include "map/detail.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <set>

namespace anatomia::map {
namespace {
using namespace std::string_view_literals;
constexpr auto kSpaces =
    u"\t\n\v\f\r \u00a0\u1680\u2000\u2001\u2002\u2003\u2004\u2005\u2006"
    u"\u2007\u2008\u2009\u200a\u2028\u2029\u202f\u205f\u3000\ufeff"sv;
constexpr auto kSeparators =
    u"_-\u2010\u2011\u2012\u2013\u2014\u2015・\uff65ー.·:;,/()[]{}「」『』【】\"'\x60"sv;
constexpr auto kBreaks = u"\u2014\u2015\u2500|/"sv;

std::string fold(std::string_view text) {
    auto units = lapilli::text::to_utf16(text);
    for (auto& unit : units) {
        if (unit >= u'ァ' && unit <= u'ヶ') unit = static_cast<char16_t>(unit - 0x60);
    }
    return lapilli::text::to_utf8(units);
}
std::string normalize(std::string_view text) {
    auto lower = detail::text_value(js::to_lower(detail::text_value(js::normalize_nfkc(text))));
    auto units = lapilli::text::to_utf16(fold(lower));
    std::erase_if(units, [](char16_t unit) {
        return kSpaces.find(unit) != kSpaces.npos || kSeparators.find(unit) != kSeparators.npos;
    });
    return lapilli::text::to_utf8(units);
}
std::string strip_task(std::string_view text) {
    constexpr std::string_view kPhrases[]{"実装する",
                                          "実装",
                                          "修正する",
                                          "修正",
                                          "追加する",
                                          "追加",
                                          "対応する",
                                          "対応",
                                          "作成する",
                                          "作成",
                                          "変更する",
                                          "変更",
                                          "改善する",
                                          "改善",
                                          "調査する",
                                          "調査",
                                          "リファクタリング",
                                          "スペック",
                                          "仕様",
                                          "設計",
                                          "タスク",
                                          "作業",
                                          "できるように",
                                          "したい",
                                          "してほしい",
                                          "ください",
                                          "する",
                                          "やる",
                                          "作る",
                                          "つくる",
                                          "直す"};
    std::string out{text};
    for (const auto phrase : kPhrases) {
        auto at = out.find(phrase);
        while (at != std::string::npos) {
            out.replace(at, phrase.size(), " ");
            at = out.find(phrase, at + 1);
        }
    }
    return out;
}
std::vector<std::string> strings(const lapilli::OrderedSet<TextKey>& keys) {
    std::vector<std::string> values;
    values.reserve(keys.size());
    for (const auto& key : keys) values.push_back(key.text);
    return values;
}
std::vector<std::string> tokens(std::string_view text, const Tokenizer& tokenize) {
    if (text.empty()) return {};
    auto normalized = detail::text_value(js::normalize_nfkc(text));
    lapilli::OrderedSet<TextKey> out;
    for (const auto& variant : {normalized, fold(normalized)}) {
        for (const auto& token : tokenize(variant)) {
            if (fold(token) == token) out.add({token});
        }
    }
    return strings(out);
}
void append_keys(std::set<std::string, detail::Utf16Less>& keys, std::string_view name) {
    const auto whole = normalize(name);
    if (lapilli::text::js_length(whole) >= 2) keys.insert(whole);
    const auto units = lapilli::text::to_utf16(name);
    std::string previous;
    std::size_t start = 0;
    for (std::size_t at = 0; at <= units.size(); ++at) {
        if (at < units.size() && kSpaces.find(units[at]) == kSpaces.npos &&
            kBreaks.find(units[at]) == kBreaks.npos)
            continue;
        auto part =
            normalize(lapilli::text::to_utf8(std::u16string_view(units).substr(start, at - start)));
        start = at + 1;
        if (lapilli::text::js_length(part) < 2) continue;
        keys.insert(part);
        if (!previous.empty()) keys.insert(previous + part);
        previous = std::move(part);
    }
}
void append_path(lapilli::OrderedSet<TextKey>& out, std::string_view segment) {
    auto dot = segment.npos;
    for (std::size_t at = 0; at < segment.size(); ++at)
        if (segment[at] == '.') dot = at;
    if (dot != segment.npos && dot + 1 < segment.size() &&
        segment.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz",
                                  dot + 1) == segment.npos)
        segment = segment.substr(0, dot);
    if (lapilli::text::js_length(segment) < 2) return;
    out.add({detail::text_value(js::to_lower(segment))});
    while (!segment.empty()) {
        const auto at = segment.find_first_of("-_.");
        auto word = segment.substr(0, at);
        if (lapilli::text::js_length(word) >= 2) out.add({detail::text_value(js::to_lower(word))});
        if (at == segment.npos) break;
        segment.remove_prefix(at + 1);
    }
}
} // namespace

MapResult<std::string> normalize_alias(std::string_view text) noexcept {
    return detail::checked(normalize, text);
}
MapResult<std::string> katakana_to_hiragana(std::string_view text) noexcept {
    return detail::checked(fold, text);
}
MapResult<std::vector<std::string>> alias_keys(std::span<const std::string> names) noexcept {
    return detail::checked([&] {
        std::set<std::string, detail::Utf16Less> keys;
        for (const auto& name : names)
            if (!name.empty()) append_keys(keys, name);
        return std::vector<std::string>(keys.begin(), keys.end());
    });
}
MapResult<std::vector<std::string>> index_tokens(std::string_view text,
                                                 const Tokenizer& tokenize) noexcept {
    return detail::checked(tokens, text, tokenize);
}
MapResult<std::vector<std::string>> query_tokens(std::string_view text,
                                                 const Tokenizer& tokenize) noexcept {
    return detail::checked([&] {
        const auto query = strip_task(text);
        return tokens(query, tokenize);
    });
}
MapResult<std::vector<BigramPair>> query_bigram_pairs(std::string_view text) noexcept {
    return detail::checked([&] {
        const auto units =
            lapilli::text::to_utf16(fold(detail::text_value(js::normalize_nfkc(strip_task(text)))));
        std::vector<BigramPair> pairs;
        std::set<std::u16string_view> seen;
        std::size_t run = 0;
        for (std::size_t at = 0; at < units.size(); ++at) {
            const auto ch = units[at];
            if ((ch >= 0x3040 && ch <= 0x30ff) || (ch >= 0x3400 && ch <= 0x9fff))
                ++run;
            else
                run = 0;
            if (run < 3) continue;
            const auto triple = std::u16string_view(units).substr(at - 2, 3);
            if (seen.insert(triple).second)
                pairs.emplace_back(lapilli::text::to_utf8(triple.substr(0, 2)),
                                   lapilli::text::to_utf8(triple.substr(1)));
        }
        return pairs;
    });
}
MapResult<std::vector<std::string>> path_tokens(std::string_view path) noexcept {
    return detail::checked([&] {
        lapilli::OrderedSet<TextKey> out;
        for (const auto& segment : lapilli::text::js_split(path, "/")) append_path(out, segment);
        return strings(out);
    });
}
} // namespace anatomia::map
