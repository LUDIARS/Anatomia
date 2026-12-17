#pragma once

#include "scene_read.hpp"
#include <string_view>
#include <span>
#include <optional>

namespace anatomia::knowledge {
enum class ReplayError { unsupported, invalid_digest, inconsistent_graph, digest_failed };

// Independent analysis of the one direct entry in ui/page.ts, in log order.
// Supply one per transaction for code-bearing chains. No inferred anchors.
struct CodeEvidence {
    std::string source_revision, name, anchor;
    bool operator==(const CodeEvidence&) const = default;
};

// Synthetic route subset only. Pin the current generation independently of
// both input bytes and projections. A valid old prefix cannot pin its own head.
[[nodiscard]] std::expected<Reference, ReplayError>
replay_scene_log(std::string_view bytes, const Generation& pinned,
                 std::span<const CodeEvidence> evidence = {});

// Adapter contract for the synthetic demo project. Each observation must
// acquire a fresh, coherent copy of the complete committed log, independent
// sync head, live source revision and corresponding analysis. Return nullopt
// if authority, freshness or completeness cannot be established.
struct SceneAuthority {
    std::string project, log, committed_head, source_revision;
    std::vector<CodeEvidence> evidence;
    bool operator==(const SceneAuthority&) const = default;
};

struct SceneSource {
    virtual ~SceneSource() = default;
    virtual std::optional<SceneAuthority> observe() = 0;
    virtual std::optional<std::string> artifact(std::string_view relative_path) = 0;
};

struct CurrentScene {
    Generation generation;
    Snapshot snapshot;
    std::vector<std::string> canonical_scenes;
};

// Single attempt. A successful result owns the checked bytes as of the
// closing observation. On conflict discard all bytes before another attempt.
[[nodiscard]] std::expected<CurrentScene, ReadError> read_current_scene(SceneSource&);
}
