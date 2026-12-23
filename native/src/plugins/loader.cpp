#include "loader.hpp"

#include <lapilli/fs.hpp>

#include <filesystem>

namespace anatomia::plugins {
std::optional<std::string> resolve_plugin_dir(const lapilli::process::EnvList& env) {
    const auto raw = lapilli::process::env_get(env, "ANATOMIA_PLUGIN_DIR");
    if (!raw || raw->empty()) return std::nullopt;
    auto path = std::filesystem::absolute(lapilli::fs::from_utf8(*raw)).lexically_normal();
    if (!path.has_filename() && path != path.root_path()) path = path.parent_path();
    return lapilli::fs::to_utf8(path);
}
} // namespace anatomia::plugins
