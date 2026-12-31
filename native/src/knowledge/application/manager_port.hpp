#pragma once

#include "knowledge/application/port.hpp"
#include "knowledge/error.hpp"

#include <memory>
#include <optional>
#include <string_view>

namespace anatomia::project {
class ProjectManager;
} // namespace anatomia::project

namespace anatomia::knowledge {

// Bind callbacks to the selected project and retain the manager for their lifetime.
[[nodiscard]] KnowledgeResult<KnowledgeProjectPort> knowledge_port_from_manager(
    std::shared_ptr<project::ProjectManager> manager,
    std::optional<std::string_view> requested_id = std::nullopt);
// Borrow a manager which outlives the port, as the servers and commands own theirs by value.
[[nodiscard]] KnowledgeResult<KnowledgeProjectPort> knowledge_port_from_manager(
    project::ProjectManager& manager, std::optional<std::string_view> requested_id = std::nullopt);

} // namespace anatomia::knowledge
