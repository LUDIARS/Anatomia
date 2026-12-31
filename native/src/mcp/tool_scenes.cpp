// @implements SPEC-knowledge-adapter-migration
#include "knowledge/application/manager_port.hpp"
#include "knowledge/application/service.hpp"
#include "knowledge/json.hpp"
#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result detail::with_knowledge(
    const ToolContext& source, const Json& args,
    const std::function<Result(knowledge::KnowledgeApplicationService&)>& run) {
    if (!source.manager) return Unexpected{Error{std::string{kManagerRequired}}};
    const auto project = project_id(args);
    if (!project) return Unexpected{project.error()};
    auto port = knowledge::knowledge_port_from_manager(*source.manager, *project);
    if (!port) return Unexpected{Error{port.error().message}};
    auto service = knowledge::KnowledgeApplicationService::create(std::move(*port));
    if (!service) return Unexpected{Error{service.error().message}};
    return run(*service);
}

Result tool_scenes(const ToolContext& source, const Json& args) {
    return detail::with_knowledge(source, args, [](auto& service) -> Result {
        const auto inspection = service.scenes().query();
        if (!inspection) return Unexpected{Error{inspection.error().message}};
        return knowledge::encode(*inspection);
    });
}
} // namespace anatomia::mcp
