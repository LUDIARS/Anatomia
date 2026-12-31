#pragma once
#include "project/manager.hpp"

#include <set>

namespace anatomia::project::detail {
struct ConfigPaths {
    std::optional<std::string> ontology;
    std::optional<std::vector<std::string>> specs;
    std::optional<std::string> knowledge;
    std::vector<std::string> inputs;
    std::vector<std::string> excluded;
};

// Require an explicitly requested write root to exist and belong to this project.
[[nodiscard]] ProjectResult<std::monostate> validate_root(
    const std::string& root_path, const std::optional<std::string>& target,
    const std::optional<std::vector<std::string>>& specs);
[[nodiscard]] bool directory(std::string_view path);

// Track warnings per manager. Invalid registry paths never suppress repository defaults.
class ConfigResolver {
public:
    [[nodiscard]] ConfigPaths resolve(const Project& project);
    // The registered ontology directory, or nullopt once it is gone from the disk.
    [[nodiscard]] std::optional<std::string> ontology_dir(const Project& project);
    [[nodiscard]] SpecConfigStatus discover(const Project& project);

private:
    std::set<std::string> warned_;
    bool available(const Project& project, std::string_view field, const std::string& path);
};
} // namespace anatomia::project::detail
