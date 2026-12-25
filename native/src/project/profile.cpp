// @spec 静的解析（解剖 → Merkle DAG → コードグラフ）
#include "fs/source_extensions.hpp"
#include "project/detect_profile.hpp"
#include "project/paths.hpp"

#include <lapilli/fs.hpp>

#include <filesystem>
#include <system_error>

namespace anatomia::project {
namespace {
namespace disk = std::filesystem;
Expected<bool, std::string> marker(const disk::path& file, disk::file_type type) {
    std::error_code ec;
    const auto status = disk::status(file, ec);
    if (ec && ec != std::errc::no_such_file_or_directory && ec != std::errc::not_a_directory)
        return Unexpected{lapilli::fs::to_utf8(file) + ": " + ec.message()};
    return status.type() == type;
}
} // namespace

GraphViewMode default_graph_view_for_paths(std::span<const std::string> paths) {
    std::size_t classes = 0;
    std::size_t functions = 0;
    for (const auto& file : paths) {
        const auto ext = extension(file);
        if (fs::cpp_source_exts().has(ext) || ext == ".cs" || ext == ".java")
            ++classes;
        else if (ext == ".ts" || ext == ".tsx" || ext == ".go")
            ++functions;
    }
    return classes > 0 && classes >= functions ? GraphViewMode::Class : GraphViewMode::Function;
}

Expected<ProjectKind, std::string> detect_project_kind(std::string_view repo_path) {
    const auto root = path::resolve(repo_path);
    if (!root) return Unexpected{std::string{node_path::to_string(root.error())}};
    auto current = lapilli::fs::from_utf8(*root);
    for (;;) {
        const auto assets = marker(current / "Assets", disk::file_type::directory);
        if (!assets) return Unexpected{assets.error()};
        const auto version =
            marker(current / "ProjectSettings" / "ProjectVersion.txt", disk::file_type::regular);
        if (!version) return Unexpected{version.error()};
        if (*assets && *version) return ProjectKind::Unity;
        auto parent = current.parent_path();
        if (parent == current) return ProjectKind::Generic;
        current = std::move(parent);
    }
}

Expected<ProjectProfile, std::string> build_project_profile(
    std::string_view repo_path, std::span<const std::string> source_paths) {
    const auto kind = detect_project_kind(repo_path);
    if (!kind) return Unexpected{kind.error()};
    return ProjectProfile{*kind, default_graph_view_for_paths(source_paths)};
}
} // namespace anatomia::project
