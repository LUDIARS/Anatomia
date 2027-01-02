// @spec 解決順序（`ProjectManager.ensureSpecConfig`）
#include "project/config_paths.hpp"

#include "core/analysis_phases.hpp"
#include "fs/walk.hpp"
#include "knowledge/base/write_root.hpp"
#include "obs/vestigium.hpp"
#include "project/paths.hpp"

#include <lapilli/fs.hpp>

#include <iostream>
#include <mutex>
#include <set>

namespace anatomia::project::detail {
namespace {
bool git_root(const std::string& dir) {
    std::error_code ec;
    return std::filesystem::exists(lapilli::fs::from_utf8(dir) / ".git", ec);
}
bool markdown(const std::string& dir) {
    return !fs::collect_project_files(dir, {".md"}, core::detail::warn_walk).empty();
}
bool available(const Project& project, std::string_view field, const std::string& path_name) {
    if (directory(path_name)) return true;
    static std::mutex mutex;
    static std::set<std::string> warned;
    const std::scoped_lock lock(mutex);
    if (warned.insert(project.id + '\0' + std::string{field} + '\0' + path_name).second) {
        std::cerr << "[anatomia] project \"" << project.id << "\": " << field
                  << " の設定先は存在しません。レジストリの設定を無視してリポジトリ既定 "
                     "(spec/domains) にフォールバックします。\n";
        obs::vg_write("warn", "project config dir missing",
                      {{"project", project.id}, {"field", field}});
    }
    return false;
}
} // namespace

bool directory(std::string_view path_name) {
    std::error_code ec;
    return std::filesystem::is_directory(lapilli::fs::from_utf8(path_name), ec);
}

ProjectResult<std::monostate> validate_root(const std::string& root_path,
                                            const std::optional<std::string>& target,
                                            const std::optional<std::vector<std::string>>& specs) {
    if (!target || target->empty()) return std::monostate{};
    if (!directory(*target))
        return Unexpected{
            ProjectError{"knowledge write root does not exist or is not a directory: " + *target}};
    const auto resolved = knowledge::resolve_knowledge_write_root({root_path, target, specs});
    if (!resolved) return Unexpected{ProjectError{resolved.error().message}};
    return std::monostate{};
}

std::optional<std::string> effective_ontology_dir(const Project& project) {
    if (!project.ontology_dir || !available(project, "ontologyDir", *project.ontology_dir))
        return std::nullopt;
    return project.ontology_dir;
}

ConfigPaths ConfigResolver::resolve(const Project& project) const {
    ConfigPaths config;
    config.ontology = effective_ontology_dir(project);
    if (config.ontology) config.inputs.push_back(*config.ontology);
    if (project.spec_dirs) {
        for (const auto& dir : *project.spec_dirs) {
            if (!available(project, "specDirs", dir)) continue;
            if (!config.specs) config.specs.emplace();
            config.specs->push_back(dir);
            config.inputs.push_back(dir);
        }
    }
    if (project.knowledge_write_root && !project.knowledge_write_root->empty())
        config.inputs.push_back(*project.knowledge_write_root);
    auto root = knowledge::resolve_knowledge_write_root(
        {project.root_path, project.knowledge_write_root, project.spec_dirs});
    if (root) {
        config.knowledge = *root;
        config.excluded.push_back(path::join(*root, "data/generated/anatomia"));
    }
    return config;
}

SpecConfigStatus ConfigResolver::discover(const Project& project) const {
    using Source = SpecConfigStatus::Source;
    if (auto dirs = resolve(project).specs)
        return {project.spec_dirs_auto.value_or(false) ? Source::Auto : Source::Configured,
                std::move(dirs)};
    if (markdown(project.root_path)) return {Source::Root, {}};
    if (git_root(project.root_path)) return {};
    std::vector<std::string> candidates;
    auto dir = project.root_path;
    for (int hop = 0; hop < 3; ++hop) {
        auto parent = path::dirname(dir);
        if (parent == dir) break;
        for (const auto* name : {"spec", "specs", "doc", "docs", "design"}) {
            auto candidate = path::join(parent, name);
            if (directory(candidate) && markdown(candidate))
                candidates.push_back(std::move(candidate));
        }
        if (git_root(parent)) break;
        dir = std::move(parent);
    }
    if (candidates.empty()) return {};
    return {Source::Auto, std::move(candidates)};
}
} // namespace anatomia::project::detail
