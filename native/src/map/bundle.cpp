#include "map/bundle.hpp"

#include "domains/core/ontology.hpp"
#include "map/detail.hpp"
#include "map/sources.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>

#include <filesystem>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace anatomia::map {
namespace {
namespace fs = std::filesystem;
using lapilli::Json;
constexpr int kWebCacheSchemaVersion = 6;

std::optional<std::string> nullable(const Json& value) {
    if (value.is_null()) return std::nullopt;
    return value.get<std::string>();
}
DomainMapKind kind_of(const Json& value) {
    for (const auto kind :
         {DomainMapKind::Content, DomainMapKind::CoreDomain, DomainMapKind::ProgramDomain,
          DomainMapKind::Spec, DomainMapKind::Scene, DomainMapKind::Service}) {
        if (value == to_string(kind)) return kind;
    }
    throw std::invalid_argument("domain-map kind");
}
std::vector<std::string> keys(const Json& object) {
    std::vector<std::string> result;
    for (auto it = object.begin(); it != object.end(); ++it) result.push_back(it.key());
    return result;
}
DomainMapLink link_of(const Json& link) {
    const auto& kind = link.at("kind");
    if (kind != "project" && kind != "service") throw std::invalid_argument("domain-map link");
    return {link.at("project").get<std::string>(),
            kind == "service" ? DomainMapLinkKind::Service : DomainMapLinkKind::Project,
            link.at("name").get<std::string>(), link.at("via").get<std::string>(), keys(link)};
}
DomainMapRecord record_of(const Json& row) {
    DomainMapRecord record;
    record.project = row.at("project").get<std::string>();
    record.kind = kind_of(row.at("kind"));
    record.name = row.at("name").get<std::string>();
    record.aliases = row.at("aliases").get<std::vector<std::string>>();
    record.core_domain = nullable(row.at("coreDomain"));
    record.program_domains = row.at("programDomains").get<std::vector<std::string>>();
    record.paths = row.at("paths").get<std::vector<std::string>>();
    record.spec = nullable(row.at("spec"));
    for (const auto& link : row.at("links").get_ref<const Json::array_t&>())
        record.links.push_back(link_of(link));
    record.description = row.at("description").get<std::string>();
    record.source_keys = keys(row);
    return record;
}
std::optional<ProjectDomainMap> decode(const Json& env, const MapProjectSource& source,
                                       std::string_view source_key, std::string_view roster_key) {
    if (env.at("version") != kWebCacheSchemaVersion) return std::nullopt;
    const auto& data = env.at("data");
    if (data.at("version") != kDomainMapVersion || data.at("sourceKey") != source_key ||
        data.at("rosterKey") != roster_key)
        return std::nullopt;
    ProjectDomainMap project;
    // Only the envelope's project id follows a registry rename. Record ids are evidence.
    project.project = source.id;
    project.built_at = data.at("builtAt").get<std::string>();
    project.source_key = source_key;
    project.roster_key = roster_key;
    for (const auto& row : data.at("records").get_ref<const Json::array_t&>())
        project.records.push_back(record_of(row));
    project.notes = data.at("notes").get<std::vector<std::string>>();
    return project;
}

std::optional<std::string> ontology_for(const MapProjectSource& source) {
    if (source.ontology_dir) return source.ontology_dir;
    const auto root = lapilli::fs::from_utf8(source.root_path);
    std::error_code error;
    const auto resolved = fs::canonical(root, error);
    if (error) return std::nullopt;
    const auto try_dir = [&](std::string_view name) -> std::optional<std::string> {
        const auto dir = root / lapilli::fs::from_utf8(name);
        if (!fs::is_directory(fs::symlink_status(dir, error))) return std::nullopt;
        const auto real = fs::canonical(dir, error);
        if (error) return std::nullopt;
        const auto rel = real.lexically_relative(resolved);
        if (rel.empty() || rel == "." || *rel.begin() == "..") return std::nullopt;
        return lapilli::fs::to_utf8(dir);
    };
    auto selected = try_dir(domains::kCommittedOntologyDirRel);
    if (selected) return selected;
    for (const auto name : domains::kLegacyOntologyDirRels) {
        selected = try_dir(name);
        if (selected) return selected;
    }
    return std::nullopt;
}
void append_prepared(DomainMapBundle& bundle, std::span<const MapProjectSource> sources,
                     std::span<const std::size_t> positions, std::string_view roster_key) {
    for (const auto at : positions) {
        const auto& source = sources[at];
        const auto key =
            detail::require(compute_map_source_key(source.root_path, ontology_for(source)));
        auto project = detail::require(read_prepared(source, key, roster_key));
        if (!project) break;
        for (const auto& note : project->notes)
            bundle.notes.push_back("[" + project->project + "] " + note);
        bundle.maps.push_back(std::move(*project));
    }
}
} // namespace

MapResult<std::optional<ProjectDomainMap>> read_prepared(const MapProjectSource& source,
                                                         std::string_view source_key,
                                                         std::string_view roster_key) noexcept {
    return detail::checked([&]() -> std::optional<ProjectDomainMap> {
        if (!source.cache_dir || source.cache_dir->empty()) return std::nullopt;
        try {
            const auto path = lapilli::fs::from_utf8(*source.cache_dir) / "web" / "domain-map.json";
            const auto input = lapilli::fs::read_file(path, lapilli::json::JsonLimits{}.max_bytes);
            if (input.status != lapilli::fs::ReadStatus::ok) return std::nullopt;
            const auto env = lapilli::json::try_parse(input.bytes);
            if (!env) return std::nullopt;
            return decode(*env, source, source_key, roster_key);
        } catch (const Json::exception&) {
            return std::nullopt;
        } catch (const std::invalid_argument&) {
            return std::nullopt;
        } catch (const fs::filesystem_error&) {
            return std::nullopt;
        }
    });
}
MapResult<DomainMapBundle> load_domain_map_bundle(std::span<const MapProjectSource> sources,
                                                  const LoadBundleOptions& options,
                                                  const Tokenizer& tokenize) noexcept {
    if (sources.empty()) return DomainMapBundle{};
    auto registry = normalize_map_sources(sources, options);
    if (!registry) return Unexpected{registry.error()};
    if (registry->positions.empty()) return DomainMapBundle{{}, {}, std::move(registry->notes)};
    if (!options.roster || options.refresh.value_or(false))
        return Unexpected{MapError{MapErrorCode::CacheMiss, "domain-map"}};
    const auto roster_key = project_codes_key(*options.roster);
    if (!roster_key) return Unexpected{roster_key.error()};
    auto result = detail::checked([&] {
        DomainMapBundle bundle;
        bundle.notes = std::move(registry->notes);
        append_prepared(bundle, sources, registry->positions, *roster_key);
        if (bundle.maps.size() == registry->positions.size())
            bundle.index = detail::require(build_domain_map_index(bundle.maps, tokenize));
        return bundle;
    });
    if (result && result->maps.size() != registry->positions.size())
        return Unexpected{MapError{MapErrorCode::CacheMiss, "domain-map"}};
    return result;
}
} // namespace anatomia::map
