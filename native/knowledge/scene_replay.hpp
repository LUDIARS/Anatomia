#pragma once

#include "scene_read.hpp"
#include <string_view>

namespace anatomia::knowledge {
enum class ReplayError { unsupported, invalid_digest, inconsistent_graph, digest_failed };

// Synthetic route subset only. Pin the current generation independently of
// both input bytes and projections. A valid old prefix cannot pin its own head.
[[nodiscard]] std::expected<Reference, ReplayError>
replay_scene_log(std::string_view bytes, const Generation& pinned);
}
