#pragma once
#include "project/manager.hpp"

#include <map>

namespace anatomia::project {
namespace detail {
struct RegistryOrder;
} // namespace detail

// Normalize a project name with NFKD before taking its lowercase ASCII slug.
[[nodiscard]] ProjectResult<std::string> slug(std::string_view name);
// Hash the slash-normalized root when no slug is available or a name is already in use.
[[nodiscard]] ProjectResult<std::string> root_hash(std::string_view path);
[[nodiscard]] ProjectResult<std::string> derive_id(const ProjectInput& input);

// Thread-safety: thread-compatible. The owning manager serializes changes to this registry.
class ProjectRegistry {
public:
    ProjectRegistry() = default;
    explicit ProjectRegistry(const RegistrySnapshot& snapshot);
    // A repeated registration for the same root retains its first timestamp.
    [[nodiscard]] ProjectResult<Project> add(const ProjectInput& input);
    [[nodiscard]] std::optional<Project> get(std::string_view id) const;
    [[nodiscard]] std::vector<Project> list() const;
    // Identity, root and creation time cannot be patched.
    [[nodiscard]] std::optional<Project> update(const Project& settings);
    [[nodiscard]] bool remove(std::string_view id);
    [[nodiscard]] std::optional<std::string> selected() const { return selected_; }
    [[nodiscard]] ProjectResult<std::monostate> select(std::string_view id);
    [[nodiscard]] RegistrySnapshot to_snapshot() const;

private:
    // Keys in a loaded JSON object retain their insertion order across updates.
    friend struct detail::RegistryOrder;
    std::map<std::string, std::vector<std::string>> keys_;
    lapilli::OrderedMap<std::string, Project> projects_;
    std::optional<std::string> selected_;
};
} // namespace anatomia::project
