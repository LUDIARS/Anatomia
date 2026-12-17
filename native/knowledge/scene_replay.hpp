#pragma once

#include "scene_read.hpp"
#include <string_view>
#include <span>

namespace anatomia::knowledge {
enum class ReplayError { unsupported, invalid_digest, inconsistent_graph, digest_failed };

// Independent analysis of the one direct entry in ui/page.ts, in log order.
// Supply one per transaction for code-bearing chains. No inferred anchors.
struct CodeEvidence {
    std::string source_revision, name, anchor;
};

// Synthetic route subset only. Pin the current generation independently of
// both input bytes and projections. A valid old prefix cannot pin its own head.
[[nodiscard]] std::expected<Reference, ReplayError>
replay_scene_log(std::string_view bytes, const Generation& pinned,
                 std::span<const CodeEvidence> evidence = {});
}
