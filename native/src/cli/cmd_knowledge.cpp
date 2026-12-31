// @implements SPEC-knowledge-adapter-migration
#include "cli/common_args.hpp"
#include "knowledge/application/manager_port.hpp"
#include "knowledge/application/service.hpp"
#include "knowledge/json.hpp"
#include "project/manager.hpp"
#include "project/paths.hpp"

#include <array>

namespace anatomia::cli {
namespace {
struct KnowledgeArgs {
    std::string_view action;
    std::optional<std::string> project;
    bool json = false;
};

Unexpected<Error> usage(std::string message) {
    return Unexpected{Error{"anatomia: " + std::move(message)}};
}

Expected<KnowledgeArgs, Error> parse(Arguments args) {
    KnowledgeArgs request;
    if (!args.empty()) request.action = args.front();
    if (request.action != "status" && request.action != "migration-plan")
        return usage("Unknown knowledge action \"" + std::string{request.action} +
                     "\". Expected: status | migration-plan");
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--project" || args[i] == "-p") {
            if (++i == args.size() || args[i].empty() || args[i].starts_with('-'))
                return usage("knowledge --project requires an id");
            request.project = args[i];
        } else if (args[i] == "--json" || args[i] == "-j") {
            request.json = true;
        } else {
            return usage("Unknown knowledge option \"" + std::string{args[i]} + "\"");
        }
    }
    return request;
}

std::string summary(const knowledge::KnowledgeStatusReport& status) {
    constexpr auto kStates = std::to_array<std::string_view>({"current", "stale", "missing"});
    auto text = "knowledge " + status.project_id + ": head " +
                status.knowledge_head.value_or("<empty>") + " / scene " +
                std::string(kStates.at(static_cast<std::size_t>(status.scene_projection)));
    if (!status.stale_reasons.empty())
        text += " / " + lapilli::text::js_join(status.stale_reasons, ", ");
    return text;
}

Result run_knowledge(const KnowledgeArgs& request) {
    auto manager = project::ProjectManager::load();
    if (!manager) return Unexpected{Error{manager.error().message}};
    auto port = knowledge::knowledge_port_from_manager(*manager, request.project);
    if (!port) return Unexpected{Error{port.error().message}};
    const auto service = knowledge::KnowledgeApplicationService::create(std::move(*port));
    if (!service) return Unexpected{Error{service.error().message}};
    if (request.action == "migration-plan") {
        const auto plan = service->plan_legacy_migration();
        if (!plan) return Unexpected{Error{plan.error().message}};
        return json_output(knowledge::encode(*plan), plan->can_apply ? 0 : 1);
    }
    const auto status = service->status();
    if (!status) return Unexpected{Error{status.error().message}};
    const int exit_code = status->rebuild_required ? 1 : 0;
    if (request.json) return json_output(knowledge::encode(*status), exit_code);
    return Output{summary(*status), exit_code};
}
} // namespace

Result cmd_knowledge(Arguments args) {
    const auto request = parse(args);
    if (!request) return Unexpected{request.error()};
    const auto cwd = project::path::resolve(".");
    if (!cwd) return Unexpected{Error{std::string{node_path::to_string(cwd.error())}}};
    return observed("knowledge", {}, *cwd, request->project,
                    [&] { return run_knowledge(*request); });
}

} // namespace anatomia::cli
