#include "map/inverted_index.hpp"

#include "map/detail.hpp"

#include <lapilli/text.hpp>

#include <algorithm>

namespace anatomia::map {
namespace {
constexpr int kName = 6;
constexpr int kDomain = 4;
constexpr int kDescription = 3;
constexpr int kPath = 2;

void add(DomainMapIndex& index, std::size_t record, const std::vector<std::string>& tokens,
         int weight) {
    for (const auto& token : tokens) {
        if (lapilli::text::js_length(token) < 2) continue;
        auto* postings = index.postings.get({token});
        // A record is indexed in one pass, so only the last posting can refer to it.
        if (!postings)
            index.postings.set({token}, {{record, weight}});
        else if (postings->back().record != record)
            postings->push_back({record, weight});
        else
            postings->back().weight = std::max(postings->back().weight, weight);
    }
}
void append_project(DomainMapIndex& index, const ProjectDomainMap& project,
                    const Tokenizer& tokenize) {
    index.projects.push_back(project.project);
    for (const auto& record : project.records) {
        const auto at = index.records.size();
        index.records.push_back(record);
        for (const auto& alias : record.aliases) {
            if (auto* records = index.alias_exact.get({alias}))
                records->push_back(at);
            else
                index.alias_exact.set({alias}, {at});
        }
        add(index, at, detail::require(index_tokens(record.name, tokenize)), kName);
        if (record.core_domain)
            add(index, at, detail::require(index_tokens(*record.core_domain, tokenize)), kDomain);
        add(index, at, detail::require(alias_keys(std::span(&record.name, 1))), kName);
        for (const auto& path : record.paths)
            add(index, at, detail::require(path_tokens(path)), kPath);
        if (record.spec) add(index, at, detail::require(path_tokens(*record.spec)), kPath);
        add(index, at, detail::require(index_tokens(record.description, tokenize)), kDescription);
    }
}
} // namespace
MapResult<int> phrase_weight(const DomainMapRecord& record, std::string_view phrase) noexcept {
    return detail::checked([&] {
        const auto contains = [&](std::string_view field) {
            return detail::require(
                       katakana_to_hiragana(detail::text_value(js::normalize_nfkc(field))))
                       .find(phrase) != std::string::npos;
        };
        if (contains(record.name)) return kName;
        if (contains(record.core_domain.value_or(""))) return kDomain;
        if (contains(record.description)) return kDescription;
        if (contains(record.spec.value_or("")) || std::ranges::any_of(record.paths, contains))
            return kPath;
        return 0;
    });
}
MapResult<DomainMapIndex> build_domain_map_index(std::span<const ProjectDomainMap> maps,
                                                 const Tokenizer& tokenize) noexcept {
    return detail::checked([&] {
        DomainMapIndex index;
        for (const auto& project : maps) append_project(index, project, tokenize);
        return index;
    });
}
} // namespace anatomia::map
