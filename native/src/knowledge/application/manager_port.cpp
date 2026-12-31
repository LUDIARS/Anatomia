#include "knowledge/application/manager_port.hpp"

#include "knowledge/persistence.hpp"
#include "project/cache.hpp"
#include "project/manager.hpp"

namespace anatomia::knowledge {
namespace {
template <class T>
KnowledgeResult<T> from_project(project::ProjectResult<T> item) {
    if (!item) return detail::knowledge_failure(KnowledgeError::Analysis, item.error().message);
    return std::move(*item);
}
} // namespace
KnowledgeResult<KnowledgeProjectPort> knowledge_port_from_manager(
    std::shared_ptr<project::ProjectManager> manager, std::optional<std::string_view> requested) {
    if (!manager)
        return detail::knowledge_failure(KnowledgeError::InvalidInput, "missing project manager");
    const auto resolved = from_project(manager->resolve_id(requested));
    if (!resolved) return Unexpected{resolved.error()};
    const auto& id = *resolved;
    auto project = manager->get(id);
    if (!project)
        return detail::knowledge_failure(KnowledgeError::Missing, "unknown project " + id);
    KnowledgeProjectPort port;
    port.project = std::make_shared<project::Project>(std::move(*project));
    port.context = [manager, id] { return from_project(manager->get_context(id)); };
    port.fingerprint = [manager, id] { return from_project(manager->fingerprint(id)); };
    port.refresh = [manager, id] {
        manager->cache().invalidate(id);
        return from_project(manager->analyze_project(id));
    };
    return port;
}
KnowledgeResult<KnowledgeProjectPort> knowledge_port_from_manager(
    project::ProjectManager& manager, std::optional<std::string_view> requested) {
    return knowledge_port_from_manager(
        std::shared_ptr<project::ProjectManager>(std::shared_ptr<void>{}, &manager), requested);
}
} // namespace anatomia::knowledge
