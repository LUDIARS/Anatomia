#include "project/map_sources.hpp"

#include "project/cache.hpp"
#include "project/config_paths.hpp"

namespace anatomia::project {
std::optional<std::string> effective_ontology_dir(const Project& project) {
    return detail::effective_ontology_dir(project);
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
