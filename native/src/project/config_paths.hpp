#pragma once
#include "project/manager.hpp"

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

// The configured ontology directory while it exists. Callers fall back to the committed one.
[[nodiscard]] std::optional<std::string> effective_ontology_dir(const Project& project);

// Track warnings per process, like Node, so a warm server reports a lost directory once.
// Invalid registry paths never suppress repository defaults.
struct ConfigResolver {
    [[nodiscard]] ConfigPaths resolve(const Project& project) const;
    [[nodiscard]] SpecConfigStatus discover(const Project& project) const;
};
} // namespace anatomia::project::detail
