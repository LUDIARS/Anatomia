#pragma once

#include "common/types.hpp"
#include "scenes/error.hpp"

#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace anatomia::integral {
struct SceneRef;
class SceneModel;
} // namespace anatomia::integral

namespace anatomia::scenes {

// Locate the project's manually curated scenes under spec/data.
[[nodiscard]] std::string scenes_path(std::string_view repo_path, std::string_view project);
// Missing and malformed legacy files map to an empty list in the Node reader.
[[nodiscard]] SceneResult<std::vector<integral::SceneRef>> load_scenes(
    std::string_view repo_path, std::string_view project) noexcept;
// The same list as written in the file, with key order and unknown fields. Adapters print this one.
[[nodiscard]] Json load_scene_records(std::string_view repo_path,
                                      std::string_view project) noexcept;
// Persist manual scenes in stable identifier order.
[[nodiscard]] SceneResult<std::monostate> save_scenes(
    std::string_view repo_path, std::string_view project,
    std::span<const integral::SceneRef> scenes) noexcept;
// Merge by ID, giving the manually edited record precedence on a collision.
[[nodiscard]] integral::SceneModel merge_scene_model(
    std::span<const integral::SceneRef> manual,
    std::span<const integral::SceneRef> discovered_scenes);

} // namespace anatomia::scenes
