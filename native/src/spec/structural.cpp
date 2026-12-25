// @spec Structural リンク
#include "spec/structural.hpp"

#include "spec/input.hpp"

#include <algorithm>
#include <map>
#include <set>
namespace anatomia::spec {
namespace {
using Words = lapilli::OrderedSet<std::string>;
void collect_words(Words& words, std::string_view input) {
    static const std::set<std::string> stop{
        "a",   "an",  "the",  "and",  "or",   "of",   "in",  "on",  "at",  "to",
        "for", "is",  "it",   "be",   "as",   "by",   "we",  "do",  "so",  "if",
        "no",  "not", "this", "that", "with", "from", "are", "was", "has", "have",
        "had", "can", "will", "may",  "each", "all",  "any", "its", "use", "used"};
    const auto separator =
        input::checked_regex(js::Regex::compile(R"([\s\-_./\(),;:'"!?<>[\]{}|]+)"));
    const auto parts = input::checked_regex(separator.split(input::lower_case(input)));
    for (const auto& part : parts) {
        if (!part || part->size() < 3) continue;
        const auto word = lapilli::text::to_utf8(*part);
        if (!stop.contains(word)) words.add(word);
    }
}
Words file_words(const std::string& path) {
    Words words;
    collect_words(words, input::path::basename(path, input::path::extname(path)));
    if (const auto source = input::read_source(path)) {
        input::each_capture(
            R"(export\s+(?:async\s+)?(?:function|class|const|let|var)\s+([A-Za-z_$][A-Za-z0-9_$]*))",
            *source, [&](const auto& name) { collect_words(words, name); });
    }
    return words;
}
// Compute intersection sizes in first keyword encounter order.
lapilli::OrderedMap<std::size_t, std::size_t> find_candidates(
    const Words& words, const std::map<std::string, std::vector<std::size_t>>& index) {
    lapilli::OrderedMap<std::size_t, std::size_t> hits;
    for (const auto& word : words) {
        const auto bucket = index.find(word);
        if (bucket == index.end()) continue;
        for (const auto id : bucket->second) {
            if (auto* count = hits.get(id))
                ++*count;
            else
                hits.set(id, 1);
        }
    }
    return hits;
}
} // namespace
Expected<std::vector<Link>, SpecDiagnostic> find_structural_links(
    std::span<const SpecClause> clauses, std::span<const std::string> code_files) noexcept {
    try {
        std::map<std::string, std::vector<std::size_t>> index;
        std::vector<std::size_t> sizes;
        for (const auto& clause : clauses) {
            Words words;
            collect_words(words, clause.heading + " " + clause.text);
            for (const auto& word : words) index[word].push_back(sizes.size());
            sizes.push_back(words.size());
        }
        std::vector<Link> links;
        for (const auto& path : code_files) {
            const auto words = file_words(path);
            const auto hits = find_candidates(words, index);
            for (const auto& [id, count] : hits) {
                const double score = static_cast<double>(count) /
                                     static_cast<double>(sizes[id] + words.size() - count);
                if (score >= 0.1)
                    links.push_back({{path},
                                     clauses[id].id,
                                     std::min(0.4 + score * 0.4, 0.8),
                                     LinkEvidence::Structural,
                                     {}});
            }
        }
        return links;
    } catch (const std::exception& error) {
        return Unexpected(SpecDiagnostic{SpecError::LinkFailed, error.what()});
    }
}
} // namespace anatomia::spec
