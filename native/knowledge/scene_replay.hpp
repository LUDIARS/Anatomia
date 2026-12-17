#pragma once

#include "scene_read.hpp"
#include <string_view>
#include <span>
#include <optional>
#include <variant>

namespace anatomia::knowledge {
enum class ReplayError { unsupported, invalid_digest, inconsistent_graph, digest_failed };

// Independent analysis of direct entries in the pinned TS sources.
// Supply one per transaction for code-bearing chains. No inferred anchors.
struct CodeEvidence {
    std::string source_revision, name, anchor;
    struct Input {
        std::string name,anchor;
        std::string path="ui/page.ts";
        unsigned start{},end{}; // zero-based code range
        bool operator==(const Input&) const = default;
    };
    std::vector<Input> additional{};
    // Only an independently pinned complete set can resolve same-ID ties.
    bool complete_direct_set{};
    std::string path="ui/page.ts";
    unsigned start{},end{};
    unsigned scene_start=1,scene_end=1; // one-based definition range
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

enum class ManifestError { unavailable, absent };
struct SceneSource {
    // Only a confirmed absent leaf in an accessible directory may report absent.
    virtual std::expected<std::string,ManifestError> scene_manifest() {
        auto bytes=artifact("scene-manifest.json");
        if (!bytes) return std::unexpected(ManifestError::unavailable);
        return std::move(*bytes);
    }
    virtual ~SceneSource() = default;
    virtual std::optional<SceneAuthority> observe() = 0;
    virtual std::optional<std::string> artifact(std::string_view relative_path) = 0;
};

struct CurrentScene {
    Generation generation;
    Snapshot snapshot;
    std::vector<std::string> canonical_scenes,scene_ids;
    // Verified by replay: reached equals direct for these route pages.
    std::vector<unsigned> direct_counts,source_lines;
};

struct MissingManifest { std::string project,head; };
// A validated predecessor is diagnostic only and carries no readable scenes.
struct StaleManifest { std::string project,head,source_revision; };
using SceneInspection = std::variant<CurrentScene,MissingManifest,StaleManifest>;
[[nodiscard]] std::expected<SceneInspection, ReadError> inspect_scene(SceneSource&);

// Single attempt. A successful result owns the checked bytes as of the
// closing observation. On conflict discard all bytes before another attempt.
[[nodiscard]] std::expected<CurrentScene, ReadError> read_current_scene(SceneSource&);
}
