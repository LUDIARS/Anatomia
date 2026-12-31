#include "web_cache/search.hpp"

#include "common/js/text.hpp"
#include "domains/retune/llm.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace anatomia::web_cache {
namespace {
constexpr std::array<std::string_view, 4> kKinds{"function", "domain", "module", "spec"};
constexpr long long kSnippet = 120;

struct Intent {
    std::vector<std::string> keywords;
    std::vector<std::string> kinds;
    std::string intent;
};

std::string lower(std::string_view text) {
    auto result = js::to_lower(text);
    return result ? std::move(*result) : std::string{text};
}

const Json* member(const Json& row, std::string_view name) {
    if (!row.is_object()) return nullptr;
    const auto found = row.find(name);
    return found == row.end() || found->is_null() ? nullptr : &*found;
}

std::string text_or(const Json& row, std::string_view name, std::string_view fallback = {}) {
    const auto* value = member(row, name);
    return value != nullptr && value->is_string() ? value->get<std::string>()
                                                  : std::string{fallback};
}

// The words of /[a-z0-9_]+/ with at least two characters.
std::vector<std::string> words(std::string_view text) {
    std::vector<std::string> result;
    std::string word;
    for (const char c : lower(text) + " ") {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') {
            word.push_back(c);
            continue;
        }
        if (word.size() >= 2) result.push_back(word);
        word.clear();
    }
    return result;
}

// Everything that a keyword can hit in an entry.
std::string blob(const Json& entry) {
    std::vector<std::string> parts;
    for (const auto* name : {"title", "text", "file", "module"}) parts.push_back(text_or(entry, name));
    std::vector<std::string> domains;
    if (const auto* list = member(entry, "domains"); list != nullptr && list->is_array())
        for (const auto& domain : *list)
            if (domain.is_string()) domains.push_back(domain.get<std::string>());
    parts.push_back(lapilli::text::js_join(domains, " "));
    return lower(lapilli::text::js_join(parts, " "));
}

Intent parse_query(const domains::LLMClient& llm, const std::string& query) {
    const auto prompt =
        "You convert a code-search query into a JSON object. The codebase index has "
        "entries of kind: function, domain, module, spec.\n"
        "Return ONLY JSON: {\"keywords\": string[], \"kinds\": string[], \"intent\": string}.\n"
        "- keywords: lowercase identifier-like terms likely to appear in code/spec "
        "(include English equivalents if the query is not English).\n"
        "- kinds: subset of [function,domain,module,spec] the user likely wants, or [] for any.\n"
        "- intent: one short sentence restating the goal.\n\n"
        "Query: " +
        query;
    const auto parsed = domains::retune::call_llm_json(llm, prompt);
    // Reading a property of null raises in Node, which lands in the same fallback.
    if (!parsed || parsed->is_null()) return {words(query), {}, {}};
    const auto list = [&](std::string_view name) {
        const auto* value = member(*parsed, name);
        return value != nullptr ? domains::retune::as_array(*value) : std::vector<Json>{};
    };
    lapilli::OrderedSet<std::string> keywords;
    for (const auto& keyword : list("keywords"))
        if (keyword.is_string()) keywords.add(keyword.get<std::string>());
    // A thin answer still finds something through the words of the query itself.
    for (const auto& word : words(query)) keywords.add(word);
    Intent result{keywords.values(), {}, text_or(*parsed, "intent")};
    for (const auto& kind : list("kinds"))
        if (kind.is_string() && std::ranges::find(kKinds, kind.get_ref<const std::string&>()) !=
                                    kKinds.end())
            result.kinds.push_back(kind.get<std::string>());
    return result;
}

Json to_result(const Json& entry, std::string_view reason) {
    auto row = Json::object();
    for (const auto* name : {"kind", "ref", "title", "file", "line", "domains", "module"})
        if (entry.contains(name)) row[name] = entry.at(name);
    row["reason"] = reason;
    return row;
}

std::string rerank_prompt(std::string_view query, std::span<const Json* const> candidates) {
    std::vector<std::string> lines;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto& entry = *candidates[i];
        const auto* text = member(entry, "text");
        const auto snippet = text_or(entry, text != nullptr ? "text" : "file");
        lines.push_back(std::to_string(i) + "\t" + text_or(entry, "kind") + "\t" +
                        text_or(entry, "ref") + "\t" + text_or(entry, "title") + "\t" +
                        lapilli::text::js_slice(snippet, 0, kSnippet));
    }
    return "Rank these code-index candidates by relevance to the query and explain each.\n"
           "Return ONLY JSON: an array of {\"ref\": string, \"reason\": string}, best first, "
           "at most " +
           std::to_string(kSearchResultLimit) + ", dropping irrelevant ones.\n\nQuery: " +
           std::string{query} + "\n\nCandidates (index\\tkind\\tref\\ttitle\\tsnippet):\n" +
           lapilli::text::js_join(lines, "\n");
}

Json rerank(const domains::LLMClient& llm, std::string_view query,
            std::span<const Json* const> candidates) {
    std::unordered_map<std::string, const Json*> by_ref;
    for (const auto* entry : candidates) by_ref.insert_or_assign(text_or(*entry, "ref"), entry);
    auto results = Json::array();
    if (const auto ranked =
            domains::retune::call_llm_json(llm, rerank_prompt(query, candidates))) {
        for (const auto& row : domains::retune::as_array(*ranked)) {
            const auto* ref = member(row, "ref");
            if (ref == nullptr || !ref->is_string()) continue;
            const auto entry = by_ref.find(ref->get<std::string>());
            if (entry == by_ref.end()) continue;
            results.push_back(to_result(*entry->second, text_or(row, "reason")));
            if (results.size() >= kSearchResultLimit) break;
        }
    }
    if (!results.empty()) return results;
    for (const auto* entry : candidates.first(std::min(candidates.size(), kSearchResultLimit)))
        results.push_back(to_result(*entry, "keyword match"));
    return results;
}
} // namespace

std::vector<const Json*> prefilter(const Json& entries, std::span<const std::string> keywords,
                                   std::span<const std::string> kinds, std::size_t limit) {
    std::vector<std::string> wanted;
    for (const auto& keyword : keywords)
        if (auto text = lower(keyword); lapilli::text::js_length(text) >= 2)
            wanted.push_back(std::move(text));
    if (wanted.empty()) return {};
    const std::unordered_set<std::string> selected{kinds.begin(), kinds.end()};
    struct Scored {
        const Json* entry;
        std::string title;
        std::size_t score;
    };
    std::vector<Scored> scored;
    for (const auto& entry : entries) {
        if (!selected.empty() && !selected.contains(text_or(entry, "kind"))) continue;
        const auto name = text_or(entry, "title");
        const auto title = lower(name);
        const auto body = blob(entry);
        std::size_t score = 0;
        for (const auto& keyword : wanted)
            score += title.contains(keyword) ? 3U : body.contains(keyword) ? 1U : 0U;
        if (score > 0) scored.push_back({&entry, name, score});
    }
    std::ranges::stable_sort(scored, [](const Scored& a, const Scored& b) {
        if (a.score != b.score) return a.score > b.score;
        return lapilli::text::js_compare(a.title, b.title) < 0;
    });
    std::vector<const Json*> result;
    for (const auto& row : std::span{scored}.first(std::min(scored.size(), limit)))
        result.push_back(row.entry);
    return result;
}

Json search_corpus(const Json& corpus, std::string_view query, const domains::LLMClient& llm) {
    const auto outcome = [&](std::string_view intent, Json results) -> Json {
        return {{"query", query}, {"intent", intent}, {"results", std::move(results)}};
    };
    const auto trimmed = lapilli::text::js_trim(query);
    if (trimmed.empty()) return outcome("", Json::array());
    const auto parsed = parse_query(llm, trimmed);
    const auto& entries = corpus.at("entries");
    auto candidates = prefilter(entries, parsed.keywords, parsed.kinds);
    // A kind that the model guessed wrong must not hide every hit.
    if (candidates.empty() && !parsed.kinds.empty())
        candidates = prefilter(entries, parsed.keywords);
    if (candidates.empty()) return outcome(parsed.intent, Json::array());
    return outcome(parsed.intent, rerank(llm, trimmed, candidates));
}

} // namespace anatomia::web_cache
