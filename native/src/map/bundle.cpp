#include "map/bundle.hpp"

#include "map/detail.hpp"
#include "obs/mutex.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <utility>

namespace anatomia::map {
namespace {
using lapilli::Json;
constexpr int kWebCacheSchemaVersion = 6;
constexpr double kRosterCacheMs = 5 * 60 * 1000;
constexpr double kSourceCheckIntervalMs = 30'000;

std::optional<std::string> nullable(const Json& value) {
    if (value.is_null()) return std::nullopt;
    return value.get<std::string>();
}
bool equals_text(const Json& value, std::string_view expected) {
    const auto* text = value.get_ptr<const std::string*>();
    return text && std::string_view{*text} == expected;
}
DomainMapKind kind_of(const Json& value) {
    for (const auto kind :
         {DomainMapKind::Content, DomainMapKind::CoreDomain, DomainMapKind::ProgramDomain,
          DomainMapKind::Spec, DomainMapKind::Scene, DomainMapKind::Service}) {
        if (equals_text(value, to_string(kind))) return kind;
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
    if (!equals_text(data.at("version"), kDomainMapVersion) ||
        !equals_text(data.at("sourceKey"), source_key) ||
        !equals_text(data.at("rosterKey"), roster_key))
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

struct CheckedMap {
    ProjectDomainMap map;
    double checked_at;
};
struct Memo {
    obs::Mutex mutex;
    std::map<TextKey, CheckedMap> maps __attribute__((guarded_by(mutex)));
    std::optional<std::pair<double, ProjectRoster>> roster __attribute__((guarded_by(mutex)));
    // Incremented by a clear, so that a load in progress does not restore what was forgotten.
    std::uint64_t epoch __attribute__((guarded_by(mutex))) = 0;
};
Memo& memo() {
    static Memo value;
    return value;
}

double wall_clock_ms() {
    return std::chrono::duration<double, std::milli>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

// Only the default lookup is shared. A caller with its own endpoint always asks it.
ProjectRoster resolve_roster(const LoadBundleOptions& options) {
    if (options.roster) return *options.roster;
    if (options.project_codes) return detail::require(fetch_project_codes(*options.project_codes));
    const auto now = wall_clock_ms();
    auto& state = memo();
    if (!options.refresh.value_or(false)) {
        const obs::LockGuard lock(state.mutex);
        if (state.roster && state.roster->first > now) return state.roster->second;
    }
    auto value = detail::require(fetch_project_codes());
    const auto lifetime = std::max(0.0, options.roster_cache_ms.value_or(kRosterCacheMs));
    const obs::LockGuard lock(state.mutex);
    state.roster = {now + lifetime, value};
    return value;
}

// The remembered map if it is recent, or if source_key proves that it is still current.
std::optional<ProjectDomainMap> remembered(const TextKey& key, std::string_view roster_key,
                                           const LoadBundleOptions& options, double now,
                                           const std::optional<std::string>& source_key) {
    auto& state = memo();
    const obs::LockGuard lock(state.mutex);
    const auto found = state.maps.find(key);
    if (found == state.maps.end() || found->second.map.roster_key != roster_key)
        return std::nullopt;
    if (source_key) {
        if (found->second.map.source_key != *source_key) return std::nullopt;
        found->second.checked_at = now;
        return found->second.map;
    }
    const auto interval =
        std::max(0.0, options.source_check_interval_ms.value_or(kSourceCheckIntervalMs));
    if (now - found->second.checked_at >= interval) return std::nullopt;
    return found->second.map;
}

ProjectDomainMap load_project(const MapProjectSource& source, const ProjectRoster& roster,
                              const LoadBundleOptions& options) {
    const auto roster_key = detail::require(project_codes_key(roster));
    const auto now = options.now_ms ? options.now_ms() : wall_clock_ms();
    const TextKey key{source.id + '\0' + source.root_path};
    const bool refresh = options.refresh.value_or(false);
    auto& state = memo();
    const auto epoch = [&] {
        const obs::LockGuard lock(state.mutex);
        return state.epoch;
    }();
    if (!refresh)
        if (auto warm = remembered(key, roster_key, options, now, std::nullopt)) return *warm;
    const auto ontology =
        source.ontology_dir ? source.ontology_dir : committed_ontology_dir(source.root_path);
    const auto source_key = detail::require(compute_map_source_key(source.root_path, ontology));
    std::optional<ProjectDomainMap> map;
    if (!refresh) {
        if (auto current = remembered(key, roster_key, options, now, source_key)) return *current;
        map = detail::require(read_prepared(source, source_key, roster_key));
    }
    if (!map)
        map = detail::require(build_project_domain_map({source.id, source.root_path, ontology},
                                                       {roster, options.now, source_key}));
    const obs::LockGuard lock(state.mutex);
    if (state.epoch == epoch) state.maps.insert_or_assign(key, CheckedMap{*map, now});
    return *map;
}
} // namespace

MapResult<std::optional<ProjectDomainMap>> read_prepared(const MapProjectSource& source,
                                                         std::string_view source_key,
                                                         std::string_view roster_key) noexcept {
    return detail::checked([&]() -> std::optional<ProjectDomainMap> {
        if (!source.cache_dir || source.cache_dir->empty()) return std::nullopt;
        try {
            const auto text = detail::read_text(lapilli::fs::from_utf8(*source.cache_dir) / "web" /
                                                "domain-map.json");
            const auto env = text ? detail::parse_json(*text) : std::nullopt;
            if (!env) return std::nullopt;
            return decode(*env, source, source_key, roster_key);
        } catch (const Json::exception&) {
            return std::nullopt;
        } catch (const std::invalid_argument&) {
            return std::nullopt;
        }
    });
}
MapResult<ProjectDomainMap> load_project_domain_map(const MapProjectSource& source,
                                                    const LoadBundleOptions& options) noexcept {
    return detail::checked([&] { return load_project(source, resolve_roster(options), options); });
}
MapResult<DomainMapBundle> load_domain_map_bundle(std::span<const MapProjectSource> sources,
                                                  const LoadBundleOptions& options,
                                                  const Tokenizer& tokenize) noexcept {
    return detail::checked([&] {
        DomainMapBundle bundle;
        if (sources.empty()) return bundle;
        auto registry = detail::require(normalize_map_sources(sources, options));
        bundle.notes = std::move(registry.notes);
        const auto roster = resolve_roster(options);
        for (const auto at : registry.positions) {
            bundle.maps.push_back(load_project(sources[at], roster, options));
            for (const auto& note : bundle.maps.back().notes)
                bundle.notes.push_back("[" + bundle.maps.back().project + "] " + note);
        }
        bundle.index = detail::require(build_domain_map_index(bundle.maps, tokenize));
        return bundle;
    });
}
void clear_domain_map_memo() noexcept {
    auto& state = memo();
    {
        const obs::LockGuard lock(state.mutex);
        ++state.epoch;
        state.maps.clear();
        state.roster.reset();
    }
    clear_project_root_memo();
}
} // namespace anatomia::map
