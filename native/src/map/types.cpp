#include "map/types.hpp"

#include "map/detail.hpp"

namespace anatomia::map {
std::string_view to_string(DomainMapKind kind) noexcept {
    switch (kind) {
        case DomainMapKind::Content: return "content";
        case DomainMapKind::CoreDomain: return "core-domain";
        case DomainMapKind::Spec: return "spec";
        case DomainMapKind::Scene: return "scene";
        case DomainMapKind::Service: return "service";
        case DomainMapKind::ProgramDomain: return "program-domain";
    }
    return {};
}
namespace {
using lapilli::Json;
Json ordered(Json fields, const std::vector<std::string>& keys) {
    if (keys.empty()) return fields;
    auto result = Json::object();
    for (const auto& key : keys)
        if (fields.contains(key)) result[key] = fields.at(key);
    for (auto it = fields.begin(); it != fields.end(); ++it)
        if (!result.contains(it.key())) result[it.key()] = it.value();
    return result;
}
Json record_json(const DomainMapRecord& record) {
    auto links = Json::array();
    for (const auto& link : record.links) {
        links.push_back(
            ordered({{"project", link.project},
                     {"kind", link.kind == DomainMapLinkKind::Service ? "service" : "project"},
                     {"name", link.name},
                     {"via", link.via}},
                    link.source_keys));
    }
    return ordered({{"project", record.project},
                    {"kind", to_string(record.kind)},
                    {"name", record.name},
                    {"aliases", record.aliases},
                    {"coreDomain", record.core_domain ? Json(*record.core_domain) : Json(nullptr)},
                    {"programDomains", record.program_domains},
                    {"paths", record.paths},
                    {"spec", record.spec ? Json(*record.spec) : Json(nullptr)},
                    {"links", links},
                    {"description", record.description}},
                   record.source_keys);
}

} // namespace
MapResult<lapilli::Json> encode_record(const DomainMapRecord& record) noexcept {
    return detail::checked(record_json, record);
}
MapResult<lapilli::Json> encode_project_map(const ProjectDomainMap& project) noexcept {
    return detail::checked([&]() -> Json {
        auto records = Json::array();
        for (const auto& record : project.records) records.push_back(record_json(record));
        return {{"version", project.version},      {"project", project.project},
                {"builtAt", project.built_at},     {"sourceKey", project.source_key},
                {"rosterKey", project.roster_key}, {"records", std::move(records)},
                {"notes", project.notes}};
    });
}
MapResult<lapilli::Json> encode_hit(const DomainMapHit& hit) noexcept {
    return detail::checked([&] {
        auto row = record_json(hit);
        row["score"] = hit.score;
        row["matched"] = hit.matched;
        return row;
    });
}
} // namespace anatomia::map
