// @spec home の解決
// @spec projects.json（レジストリ）
#include "project/store.hpp"

#include "common/environment.hpp"
#include "project/paths.hpp"
#include "project/query.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#ifndef _WIN32
#include <pwd.h>
#include <unistd.h>
#endif

namespace anatomia::project {
namespace {
constexpr std::array kLanguages{"cpp", "c_sharp", "typescript", "tsx"};

ProjectResult<std::string> user_home() {
#ifdef _WIN32
    if (const auto home = anatomia::read_environment_variable("USERPROFILE")) return *home;
#else
    if (const auto* home = std::getenv("HOME")) return std::string{home};
    std::array<char, 16384> buffer{};
    passwd entry{};
    passwd* result = nullptr;
    if (getpwuid_r(geteuid(), &entry, buffer.data(), buffer.size(), &result) == 0 && result &&
        result->pw_dir)
        return std::string{result->pw_dir};
#endif
    return Unexpected{ProjectError{"unable to determine user home"}};
}

} // namespace

Json detail::project_json(const Project& p) {
    Json value = {{"id", p.id}, {"name", p.name}, {"rootPath", p.root_path}};
    if (p.languages) {
        auto& languages = value["languages"] = Json::array();
        for (auto lang : *p.languages)
            languages.push_back(kLanguages.at(static_cast<std::size_t>(lang)));
    }
    if (p.ontology_dir) value["ontologyDir"] = *p.ontology_dir;
    if (p.spec_dirs) value["specDirs"] = *p.spec_dirs;
    if (p.knowledge_write_root) value["knowledgeWriteRoot"] = *p.knowledge_write_root;
    value["addedAt"] = p.added_at;
    if (p.spec_dirs_auto) value["specDirsAuto"] = *p.spec_dirs_auto;
    return value;
}

void detail::RegistryOrder::restore(ProjectRegistry& registry, const Json& projects) {
    for (const auto& item : projects) {
        auto& fields = registry.keys_[item.at("id").get<std::string>()];
        fields.clear();
        for (auto it = item.begin(); it != item.end(); ++it) fields.push_back(it.key());
    }
}

Json detail::RegistryOrder::encode(const ProjectRegistry& registry, const Project& project) {
    auto fields = project_json(project);
    const auto found = registry.keys_.find(project.id);
    if (found == registry.keys_.end()) return fields;
    auto result = Json::object();
    for (const auto& key : found->second)
        if (fields.contains(key)) result[key] = fields.at(key);
    return result;
}

namespace {
Project decode(const Json& value) {
    Project p;
    value.at("id").get_to(p.id);
    value.at("name").get_to(p.name);
    value.at("rootPath").get_to(p.root_path);
    value.at("addedAt").get_to(p.added_at);
    if (value.contains("languages")) {
        p.languages.emplace();
        for (const auto& name : value.at("languages").get<std::vector<std::string>>()) {
            const auto found = std::ranges::find(kLanguages, name);
            if (found == kLanguages.end()) throw std::invalid_argument{"unknown language"};
            p.languages->push_back(static_cast<Lang>(found - kLanguages.begin()));
        }
    }
    if (value.contains("ontologyDir")) value.at("ontologyDir").get_to(p.ontology_dir.emplace());
    if (value.contains("specDirs")) value.at("specDirs").get_to(p.spec_dirs.emplace());
    if (value.contains("knowledgeWriteRoot"))
        value.at("knowledgeWriteRoot").get_to(p.knowledge_write_root.emplace());
    if (value.contains("specDirsAuto")) value.at("specDirsAuto").get_to(p.spec_dirs_auto.emplace());
    return p;
}

void migrate(RegistrySnapshot& snapshot) {
    if (std::ranges::find(snapshot.projects, "anatomia", &Project::id) != snapshot.projects.end())
        return;
    for (auto& p : snapshot.projects) {
        if (p.id != "default" || p.name != "default") continue;
        const auto tail = node_path::posix::basename(slashes(p.root_path));
        if (lapilli::text::ascii_lower(tail) != "anatomia") continue;
        p.id = "anatomia";
        p.name = p.id;
        auto* selected = std::get_if<std::string>(&snapshot.selected);
        if (selected && *selected == "default") *selected = p.id;
    }
}
} // namespace

ProjectResult<std::string> resolve_home(std::optional<std::string_view> home) {
    if (home && !lapilli::text::js_trim(*home).empty()) return std::string{*home};
    if (const auto env = anatomia::read_environment_variable("ANATOMIA_HOME");
        env && !lapilli::text::js_trim(*env).empty())
        return *env;
    auto local = path::resolve(".anatomia");
    if (!local) return Unexpected{ProjectError{std::string{node_path::to_string(local.error())}}};
    std::error_code ec;
    if (std::filesystem::exists(lapilli::fs::from_utf8(*local) / "projects.json", ec))
        return std::move(*local);
    auto user = user_home();
    if (!user) return Unexpected{user.error()};
    return path::join(*user, ".anatomia");
}

ProjectResult<std::string> registry_path(std::optional<std::string_view> home) {
    auto dir = resolve_home(home);
    if (!dir) return Unexpected{dir.error()};
    return path::join(*dir, "projects.json");
}

ProjectResult<std::string> cache_root(std::optional<std::string_view> home) {
    auto dir = resolve_home(home);
    if (!dir) return Unexpected{dir.error()};
    return path::join(*dir, "cache");
}

ProjectResult<ProjectRegistry> load_registry(std::optional<std::string_view> home) {
    auto file = registry_path(home);
    if (!file) return Unexpected{file.error()};
    auto input = lapilli::fs::read_file(lapilli::fs::from_utf8(*file), 0x1fffffe8);
    if (input.status != lapilli::fs::ReadStatus::ok) return ProjectRegistry{};
    try {
        auto data = lapilli::json::parse(lapilli::text::sanitize_utf8(input.bytes),
                                         {.max_bytes = 0x1fffffe8, .max_elements = 0x1fffffe8});
        if (!data.contains("projects") || !data.at("projects").is_array()) return ProjectRegistry{};
        RegistrySnapshot snapshot;
        if (data.contains("selected") && data.at("selected").is_string())
            snapshot.selected = data.at("selected").get<std::string>();
        for (const auto& p : data.at("projects")) snapshot.projects.push_back(decode(p));
        migrate(snapshot);
        ProjectRegistry registry{snapshot};
        detail::RegistryOrder::restore(registry, data.at("projects"));
        return registry;
    } catch (const lapilli::json::JsonError&) {
        return ProjectRegistry{};
    } catch (const Json::exception& e) {
        return Unexpected{ProjectError{e.what()}};
    } catch (const std::invalid_argument& e) {
        return Unexpected{ProjectError{e.what()}};
    }
}

ProjectResult<std::string> save_registry(const ProjectRegistry& registry,
                                         std::optional<std::string_view> home) {
    auto file = registry_path(home);
    if (!file) return Unexpected{file.error()};
    const auto snapshot = registry.to_snapshot();
    const auto* selected = std::get_if<std::string>(&snapshot.selected);
    Json data = {{"version", RegistrySnapshot::kVersion},
                 {"selected", selected ? Json(*selected) : Json(nullptr)},
                 {"projects", Json::array()}};
    for (const auto& p : snapshot.projects)
        data.at("projects").push_back(detail::RegistryOrder::encode(registry, p));
    try {
        lapilli::fs::write_file(lapilli::fs::from_utf8(*file),
                                lapilli::json::stringify(data, 2) + "\n");
        return file;
    } catch (const lapilli::fs::FsError& e) {
        return Unexpected{ProjectError{e.what()}};
    }
}
} // namespace anatomia::project
