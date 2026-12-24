// Domain: delivery-surface
#pragma once

#include "common/types.hpp"

#include <optional>
#include <string>
#include <vector>

namespace anatomia::project {

// Persisted registration, separate from its live analysis.
struct Project {
    std::string id;
    std::string name;
    std::string root_path;
    std::optional<std::vector<Lang>> languages;
    std::optional<std::string> ontology_dir;
    std::optional<std::vector<std::string>> spec_dirs;
    std::optional<std::string> knowledge_write_root;
    std::optional<bool> spec_dirs_auto;
    std::string added_at;
};

// Caller-provided settings before id and timestamp assignment.
struct ProjectInput {
    std::string name;
    std::string root_path;
    std::optional<std::string> id;
    std::optional<std::vector<Lang>> languages;
    std::optional<std::string> ontology_dir;
    std::optional<std::vector<std::string>> spec_dirs;
    std::optional<std::string> knowledge_write_root;
};

// Versioned projects.json payload with a possibly absent or cleared selection.
struct RegistrySnapshot {
    static constexpr int kVersion = 1;
    OptionalNullable<std::string> selected;
    std::vector<Project> projects;
};

} // namespace anatomia::project
