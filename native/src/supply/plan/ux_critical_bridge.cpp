#include "supply/plan/ux_critical_bridge.hpp"

#include "knowledge/domain/ux_critical.hpp"
#include "knowledge/log.hpp"
#include "map/node_error.hpp"
#include "project/paths.hpp"
#include "supply/plan/detail.hpp"

#include <filesystem>
#include <system_error>

namespace anatomia::supply {
namespace {
namespace fs = std::filesystem;

// Only ENOENT means that the repository has no log. ENOTDIR and EACCES are failures.
bool exists(const std::string& path, std::string_view call) {
    std::error_code error;
    const auto status = fs::status(lapilli::fs::from_utf8(path), error);
    if (error == std::errc::no_such_file_or_directory) return false;
    if (error)
        throw std::runtime_error(
            map::node_error(error.value(), std::string{call} + " '" + path + "'"));
    return status.type() != fs::file_type::not_found;
}

std::vector<std::string> resolve(const UxCriticalBridgeInput& input) {
    const auto path =
        knowledge_log_path_for(input.repo_path, input.project_id, input.knowledge_write_root);
    if (!exists(path, "open")) return {};
    const auto log = map::detail::read_text(lapilli::fs::from_utf8(path));
    if (!log) {
        const bool directory = fs::is_directory(lapilli::fs::from_utf8(path));
        throw std::runtime_error(map::node_error(directory ? EISDIR : EACCES,
                                                 directory ? "read" : "open '" + path + "'"));
    }
    const auto state = plan_detail::require(knowledge::replay_knowledge_log(*log));
    const knowledge::UxCriticalSurface none;
    const auto findings =
        knowledge::derive_ux_critical_domains(state, input.surface ? *input.surface : none);
    std::vector<knowledge::DetectionDomainImplementors> detections;
    for (const auto& [domain, implementors] : input.detections)
        detections.push_back({domain, implementors});
    return knowledge::resolve_ux_critical_detection_domains(
        state, knowledge::ux_critical_domain_ids(findings), detections);
}
} // namespace

std::string knowledge_log_path_for(std::string_view repo_path, std::string_view project_id,
                                   std::optional<std::string_view> knowledge_write_root) {
    const auto root = knowledge_write_root ? std::string{*knowledge_write_root}
                                           : project::path::join(repo_path, "spec");
    return project::path::join(project::path::join(root, "data/domain-map"),
                               std::string{project_id} + ".knowledge.jsonl");
}

SupplyResult<bool> has_knowledge_log(std::string_view repo_path, std::string_view project_id,
                                     std::optional<std::string_view> knowledge_write_root) {
    return plan_detail::checked(SupplyError::Io, [&] {
        return exists(knowledge_log_path_for(repo_path, project_id, knowledge_write_root),
                      "access");
    });
}

// The business and detection taxonomies are different namespaces. Never match them by name: go
// through the approved ownership of code symbols.
SupplyResult<std::vector<std::string>> resolve_ux_critical_domain_names(
    const UxCriticalBridgeInput& input) {
    return plan_detail::checked(SupplyError::Analysis, [&] { return resolve(input); });
}
} // namespace anatomia::supply
