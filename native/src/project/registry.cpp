// @spec projects.json（レジストリ）
#include "project/registry.hpp"

#include "common/js/text.hpp"
#include "dag/hash.hpp"
#include "project/paths.hpp"

#include <lapilli/text.hpp>

#include <chrono>
#include <format>

namespace anatomia::project {
namespace {
std::string normalized(std::string_view path) {
    auto result = slashes(std::string{path});
    while (result.ends_with('/')) result.pop_back();
    return result;
}
} // namespace

ProjectResult<std::string> slug(std::string_view name) {
    auto decomposed = js::normalize_nfkd(name);
    if (!decomposed)
        return Unexpected{ProjectError{std::string{js::to_string(decomposed.error())}}};
    auto lower = js::to_lower(*decomposed);
    if (!lower) return Unexpected{ProjectError{std::string{js::to_string(lower.error())}}};
    std::string result;
    bool sep = false;
    for (const auto c : *lower) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            if (sep) result.push_back('-');
            result.push_back(c);
            sep = false;
        } else
            sep = !result.empty();
    }
    return result;
}

ProjectResult<std::string> root_hash(std::string_view path) {
    auto hash = dag::sha256_hex(normalized(path));
    if (!hash) return Unexpected{ProjectError{"root path digest failed"}};
    return hash->substr(0, 12);
}

ProjectResult<std::string> derive_id(const ProjectInput& input) {
    if (input.id) {
        auto trimmed = lapilli::text::js_trim(*input.id);
        if (!trimmed.empty()) {
            auto id = slug(*input.id);
            if (!id || !id->empty()) return id;
            return trimmed;
        }
    }
    auto id = slug(input.name);
    if (!id || !id->empty()) return id;
    auto hash = root_hash(input.root_path);
    if (!hash) return Unexpected{hash.error()};
    return "p_" + *hash;
}

ProjectRegistry::ProjectRegistry(const RegistrySnapshot& snapshot) {
    for (const auto& p : snapshot.projects) projects_.set(p.id, p);
    const auto* id = std::get_if<std::string>(&snapshot.selected);
    if (id && !id->empty() && projects_.has(*id))
        selected_ = *id;
    else if (!projects_.empty())
        selected_ = projects_.begin()->first;
}

ProjectResult<Project> ProjectRegistry::add(const ProjectInput& input) {
    auto id = derive_id(input);
    if (!id) return Unexpected{id.error()};
    const auto* existing = projects_.get(*id);
    if (existing && normalized(existing->root_path) != normalized(input.root_path)) {
        auto hash = root_hash(input.root_path);
        if (!hash) return Unexpected{hash.error()};
        *id += "-" + *hash;
    }
    const auto now =
        std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    Project p{*id,
              input.name,
              input.root_path,
              input.languages,
              input.ontology_dir,
              input.spec_dirs,
              input.knowledge_write_root,
              {},
              existing ? existing->added_at : std::format("{:%FT%T}Z", now)};
    keys_.erase(*id);
    projects_.set(*id, p);
    if (!selected_) selected_ = *id;
    return p;
}

std::optional<Project> ProjectRegistry::get(std::string_view id) const {
    return projects_.get_copy(std::string{id});
}

std::vector<Project> ProjectRegistry::list() const {
    std::vector<Project> items;
    for (const auto& [id, project] : projects_) items.push_back(project);
    return items;
}

std::optional<Project> ProjectRegistry::update(const Project& settings) {
    auto* p = projects_.get(settings.id);
    if (!p) return std::nullopt;
    if (auto found = keys_.find(settings.id); found != keys_.end()) {
        auto& keys = found->second;
        const auto patch = [&](std::string_view field, bool present) {
            if (!present)
                std::erase(keys, field);
            else if (std::ranges::find(keys, field) == keys.end())
                keys.emplace_back(field);
        };
        patch("languages", settings.languages.has_value());
        patch("ontologyDir", settings.ontology_dir.has_value());
        patch("specDirs", settings.spec_dirs.has_value());
        patch("specDirsAuto", settings.spec_dirs_auto.has_value());
        patch("knowledgeWriteRoot", settings.knowledge_write_root.has_value());
    }
    p->name = settings.name;
    p->languages = settings.languages;
    p->ontology_dir = settings.ontology_dir;
    p->spec_dirs = settings.spec_dirs;
    p->knowledge_write_root = settings.knowledge_write_root;
    p->spec_dirs_auto = settings.spec_dirs_auto;
    return *p;
}

bool ProjectRegistry::remove(std::string_view id) {
    if (!projects_.erase(std::string{id})) return false;
    keys_.erase(std::string{id});
    if (selected_ == id) {
        selected_.reset();
        if (!projects_.empty()) selected_ = projects_.begin()->first;
    }
    return true;
}
ProjectResult<std::monostate> ProjectRegistry::select(std::string_view id) {
    if (!projects_.has(std::string{id}))
        return Unexpected{
            ProjectError{"ProjectRegistry.select: unknown project \"" + std::string{id} + "\""}};
    selected_ = id;
    return std::monostate{};
}
RegistrySnapshot ProjectRegistry::to_snapshot() const {
    RegistrySnapshot snapshot;
    snapshot.selected = nullptr;
    if (selected_) snapshot.selected = *selected_;
    snapshot.projects = list();
    return snapshot;
}
} // namespace anatomia::project
