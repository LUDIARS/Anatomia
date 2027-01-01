// @spec project サブコマンド
// @spec project analyze の部分実行フラグ
#include "entrypoints/types.hpp"
#include "knowledge/application/manager_port.hpp"
#include "knowledge/application/service.hpp"
#include "project/cache.hpp"
#include "project/paths.hpp"
#include "project/query_adapters.hpp"

#include <algorithm>
#include <array>

namespace anatomia::cli {
namespace {
using project::ProjectManager;
using project::SpecConfigStatus;

// Borrow argument text only during this invocation of the CLI registry.
struct RequestView {
    std::string_view action;
    std::vector<std::string_view> positionals;
    bool json = false;
    core::AnalysisScope scope;
    std::optional<std::vector<std::string>> dirs;
    bool clear = false;
};

Expected<RequestView, Error> parse(Arguments args) {
    constexpr std::array kActions{"add", "list", "remove", "analyze", "spec"};
    RequestView request;
    if (!args.empty()) request.action = args.front();
    if (std::ranges::find(kActions, request.action) == kActions.end())
        return Unexpected{Error{"anatomia: Unknown project action \"" +
                                std::string{request.action} +
                                "\". Expected: add | list | remove | analyze | spec"}};
    for (std::size_t i = 1; i < args.size(); ++i) {
        const auto arg = args[i];
        if (arg == "--json" || arg == "-j")
            request.json = true;
        else if (arg == "--no-domains")
            request.scope.domains = false;
        else if (arg == "--no-spec")
            request.scope.spec = false;
        else if (arg == "--clear")
            request.clear = true;
        else if (arg == "--path" || arg == "--set") {
            if (++i == args.size() || args[i].empty())
                return Unexpected{Error{arg == "--path"
                                            ? "anatomia: --path expects a repo-relative path prefix"
                                            : "anatomia: --set expects a spec dir path"}};
            auto& paths = arg == "--path" ? request.scope.paths : request.dirs;
            if (!paths) paths.emplace();
            paths->emplace_back(args[i]);
        } else
            request.positionals.push_back(arg);
    }
    if (request.action != "analyze" && core::is_partial_scope(request.scope))
        return Unexpected{
            Error{"anatomia: --path / --no-domains / --no-spec only apply to `project analyze`"}};
    if (request.action != "spec" && (request.dirs || request.clear))
        return Unexpected{Error{"anatomia: --set / --clear only apply to `project spec`"}};
    if (request.dirs && request.clear)
        return Unexpected{Error{"anatomia: --set and --clear are mutually exclusive"}};
    return request;
}

std::string note(const SpecConfigStatus& status) {
    if (status.source == SpecConfigStatus::Source::Auto)
        return "\n  spec: auto-detected -> " +
               (status.dirs ? lapilli::text::js_join(*status.dirs, ", ") : "");
    if (status.source == SpecConfigStatus::Source::Missing)
        return "\n  spec: NOT FOUND — no markdown under the project root and no spec/docs "
               "candidate nearby.\n"
               "        Point Anatomia at the spec tree: anatomia project spec <id> --set <dir>";
    return "";
}

Result spec(ProjectManager& manager, const std::string& id, const RequestView& request) {
    if (request.dirs || request.clear) {
        auto dirs = request.dirs;
        if (dirs) {
            const auto project = manager.get(id);
            if (!project) return Output{"ProjectManager: unknown project \"" + id + "\"", 1};
            for (auto& dir : *dirs) {
                auto path = project::path::resolve(project->root_path, dir);
                if (!path) return Output{std::string{node_path::to_string(path.error())}, 1};
                dir = std::move(*path);
            }
        }
        const auto updated = manager.update_spec_dirs(id, dirs);
        if (!updated) return Output{updated.error().message, 1};
    }
    const auto status = manager.ensure_spec_config(id);
    if (!status) return Unexpected{Error{status.error().message}};
    const auto description = project::detail::spec_config_json(*status, Json{{"project", id}});
    if (request.json) return detail::formatted(description);
    auto text = "spec source for \"" + id + "\": " + description.at("source").get<std::string>();
    if (status->dirs)
        for (const auto& dir : *status->dirs) text += "\n  " + dir;
    return Output{
        text + note(*status) +
        "\n  (set: anatomia project spec <id> --set <dir> [--set <dir>...] / clear: --clear)"};
}

// The entry graph rides on a full analysis, so a write failure is reported and never fails it.
Json sync_entrypoints(ProjectManager& manager, const std::string& id) {
    const auto skipped = [](const std::string& reason) {
        return Json{{"status", "skipped"}, {"reason", reason}};
    };
    auto port = knowledge::knowledge_port_from_manager(manager, id);
    if (!port) return skipped(port.error().message);
    auto service = knowledge::KnowledgeApplicationService::create(std::move(*port));
    if (!service) return skipped(service.error().message);
    const auto result = service->entrypoints().sync();
    if (!result) return skipped(result.error().message);
    return {{"status", "synced"}, {"entries", result->manifest.graph->entries.size()}};
}

std::string entrypoint_note(const Json& entrypoints) {
    if (entrypoints.at("status") == "synced")
        return "入口: " + std::to_string(entrypoints.at("entries").get<std::size_t>()) + " entries";
    return "入口: skipped (" + entrypoints.at("reason").get<std::string>() + ")";
}

struct PartialNote {
    Json json = Json::object();
    std::vector<std::string> flags;
};

PartialNote describe(const core::AnalysisScope& scope) {
    PartialNote partial;
    if (scope.paths) {
        partial.json["paths"] = *scope.paths;
        partial.flags.push_back("paths=" + lapilli::text::js_join(*scope.paths, ","));
    }
    if (scope.domains == false) {
        partial.json["domains"] = false;
        partial.flags.emplace_back("no-domains");
    }
    if (scope.spec == false) {
        partial.json["spec"] = false;
        partial.flags.emplace_back("no-spec");
    }
    return partial;
}

Result analyze(ProjectManager& manager, const std::string& id, const RequestView& request) {
    const auto before = manager.cache().hits();
    const auto result = manager.analyze_project(id, request.scope);
    if (!result) return Unexpected{Error{result.error().message}};
    const auto& context = **result;
    const bool hit = manager.cache().hits() > before;
    const auto status = manager.ensure_spec_config(id);
    if (!status) return Unexpected{Error{status.error().message}};
    const auto entrypoints = context.partial
                                 ? Json{{"status", "skipped"}, {"reason", "partial analysis"}}
                                 : sync_entrypoints(manager, id);
    std::optional<PartialNote> partial;
    if (context.partial) partial = describe(*context.partial);
    const auto files = context.files.size();
    const auto functions = context.functions.size();
    if (request.json) {
        Json report{{"project", id},
                    {"files", files},
                    {"functions", functions},
                    {"cacheHit", hit},
                    {"specConfig", project::detail::spec_config_json(*status)},
                    {"entrypoints", entrypoints}};
        if (partial) report["partial"] = partial->json;
        return detail::formatted(report);
    }
    auto text = "analyzed \"" + id + "\": " + std::to_string(files) + " files, " +
                std::to_string(functions) + " functions";
    if (hit) text += " (cache hit)";
    if (partial) text += " [partial: " + lapilli::text::js_join(partial->flags, " ") + "]";
    return Output{text + "\n" + entrypoint_note(entrypoints) + note(*status)};
}

Result run_project(ProjectManager& manager, const RequestView& request) {
    const auto& pos = request.positionals;
    if (request.action == "list") {
        if (request.json) return detail::formatted(project::detail::list_json(manager));
        const auto projects = manager.list();
        if (projects.empty()) return Output{"(no projects registered)"};
        std::string text;
        for (const auto& p : projects) {
            if (!text.empty()) text += '\n';
            text += (p.id == manager.selected() ? "* " : "  ") + p.id + "\t" + p.name + "\t" +
                    p.root_path;
        }
        return Output{std::move(text)};
    }
    if (request.action == "add") {
        if (pos.size() < 2 || pos[0].empty() || pos[1].empty())
            return Output{"usage: anatomia project add <name> <path>", 1};
        auto root = project::path::resolve(pos[1]);
        if (!root) return Unexpected{Error{std::string{node_path::to_string(root.error())}}};
        project::ProjectInput input;
        input.name = pos[0];
        input.root_path = std::move(*root);
        const auto project = manager.add_project(input);
        if (!project) return Unexpected{Error{project.error().message}};
        if (request.json) return detail::formatted(project::detail::project_json(*project));
        return Output{"added project \"" + project->id + "\" -> " + project->root_path};
    }
    if (request.action == "remove") {
        if (pos.empty() || pos.front().empty())
            return Output{"usage: anatomia project remove <id>", 1};
        const std::string id{pos.front()};
        const auto removed = manager.remove_project(id);
        if (!removed) return Unexpected{Error{removed.error().message}};
        if (request.json)
            return detail::formatted({{"removed", *removed}, {"id", id}}, *removed ? 0 : 1, 0);
        if (!*removed) return Output{"no such project \"" + id + "\"", 1};
        return Output{"removed project \"" + id + "\""};
    }
    const auto id = pos.empty() ? manager.resolve_id() : manager.resolve_id(pos.front());
    if (!id) return Output{id.error().message, 1};
    return request.action == "spec" ? spec(manager, *id, request) : analyze(manager, *id, request);
}
} // namespace

Result cmd_project(Arguments args) {
    const auto request = parse(args);
    if (!request) return Unexpected{request.error()};
    const auto cwd = project::path::resolve(".");
    if (!cwd) return Unexpected{Error{std::string{node_path::to_string(cwd.error())}}};
    return detail::observed("project", request->action, *cwd, {}, [&]() -> Result {
        auto manager = ProjectManager::load();
        if (!manager) return Unexpected{Error{manager.error().message}};
        return run_project(*manager, *request);
    });
}
} // namespace anatomia::cli
