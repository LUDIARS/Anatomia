#include "project/map_sources.hpp"

#include "obs/mutex.hpp"
#include "obs/vestigium.hpp"
#include "project/cache.hpp"
#include "project/config_paths.hpp"

#include <set>

namespace anatomia::project {
namespace {
struct Warned {
    obs::Mutex mutex;
    std::set<std::string> keys __attribute__((guarded_by(mutex)));
};

bool first_warning(const std::string& key) {
    static Warned warned;
    const obs::LockGuard lock(warned.mutex);
    return warned.keys.insert(key).second;
}
} // namespace

std::optional<std::string> effective_ontology_dir(const Project& project) {
    if (!project.ontology_dir || detail::directory(*project.ontology_dir))
        return project.ontology_dir;
    if (first_warning(project.id + '\0' + *project.ontology_dir)) {
        obs::vg_console("warn",
                        "[anatomia] project \"" + project.id +
                            "\": ontologyDir の設定先は存在しません。レジストリの設定を"
                            "無視してリポジトリ既定 (spec/domains) にフォールバックします。");
        // The local path often contains a user name. The project and field identify the entry.
        obs::vg_write("warn", "project config dir missing",
                      {{"project", project.id}, {"field", "ontologyDir"}});
    }
    return std::nullopt;
}

ProjectResult<std::vector<map::MapProjectSource>> map_sources(ProjectManager& manager) {
    std::vector<map::MapProjectSource> sources;
    for (const auto& project : manager.list()) {
        auto cache = manager.cache().dir_for(project.id);
        if (!cache) return Unexpected{cache.error()};
        map::MapProjectSource source;
        source.id = project.id;
        source.root_path = project.root_path;
        source.ontology_dir = effective_ontology_dir(project);
        source.cache_dir = std::move(cache).value();
        sources.push_back(std::move(source));
    }
    return sources;
}
} // namespace anatomia::project
