#include "map/format.hpp"

#include "map/detail.hpp"

#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>

namespace anatomia::map {
namespace {
std::string paths(const std::vector<std::string>& values) {
    constexpr std::size_t kMaxPaths = 3;
    const auto count = std::min(kMaxPaths, values.size());
    std::string out;
    for (std::size_t at = 0; at < count; ++at) {
        if (at != 0) out += ", ";
        out += values[at];
    }
    if (count < values.size()) out += " ほか" + std::to_string(values.size() - count) + "件";
    return out;
}
bool show_core(const DomainMapRecord& record) {
    return record.core_domain && !record.core_domain->empty() && *record.core_domain != record.name;
}
std::string links(const DomainMapRecord& record, bool via) {
    std::vector<std::string> parts;
    for (const auto& link : record.links)
        parts.push_back(via ? link.name + " (" + link.via + ")" : link.name);
    return lapilli::text::js_join(parts, ", ");
}
std::string line(const DomainMapHit& hit) {
    std::string out =
        hit.project + " → " + hit.name + " [" + std::string(to_string(hit.kind)) + "]";
    if (show_core(hit)) out += " → " + *hit.core_domain;
    out += " → ";
    out += hit.paths.empty() ? "(パス宣言なし)" : paths(hit.paths);
    if (!hit.links.empty()) out += " → " + links(hit, false);
    return out + "  (score " + lapilli::json::number_to_js_string(hit.score) + ")";
}
void append_record(std::string& out, const DomainMapRecord& record) {
    out += "\n  - [" + std::string(to_string(record.kind)) + "] " + record.name;
    if (show_core(record)) out += "\n      コアドメイン: " + *record.core_domain;
    if (!record.program_domains.empty())
        out += "\n      層: " + lapilli::text::js_join(record.program_domains, ", ");
    if (!record.paths.empty()) out += "\n      パス: " + paths(record.paths);
    if (record.spec && !record.spec->empty()) out += "\n      spec: " + *record.spec;
    if (!record.links.empty()) out += "\n      関連: " + links(record, true);
}
} // namespace
MapResult<std::string> hit_line(const DomainMapHit& hit) noexcept {
    return detail::checked(line, hit);
}
MapResult<std::string> format_search_hits(std::string_view query,
                                          std::span<const DomainMapHit> hits) noexcept {
    return detail::checked([&] {
        std::string out = "ドメインマップ検索: " + std::string(query);
        if (hits.empty()) out += "\n  " + std::string(kNoHitMessage);
        for (std::size_t at = 0; at < hits.size(); ++at)
            out += "\n  " + std::to_string(at + 1) + ". " + line(hits[at]);
        return out;
    });
}
MapResult<std::string> format_project_map(const ProjectDomainMap& project) noexcept {
    return detail::checked([&] {
        std::string out = "ドメインマップ: " + project.project + " (" +
                          std::to_string(project.records.size()) + " 件, built " +
                          project.built_at + ")";
        for (const auto& note : project.notes) out += "\n  note: " + note;
        for (const auto& record : project.records) {
            append_record(out, record);
        }
        return out;
    });
}
} // namespace anatomia::map
