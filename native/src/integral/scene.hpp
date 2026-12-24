// Domain: integral-search
#pragma once

#include "common/expected.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::dynamic {
enum class TraceError : std::uint8_t;
struct PhaseSignature;
class TraceSource;
} // namespace anatomia::dynamic

namespace anatomia::integral {

// User-facing scene identity and the domains active in that scene.
struct SceneRef {
    std::string id;
    std::optional<std::string> label;
    std::vector<std::string> domains;
};

// Own the scene list and indexes for id and domain lookups.
class SceneModel {
public:
    // Returned references borrow the model owned by the caller.
    [[nodiscard]] const std::vector<SceneRef>& scenes() const [[clang::lifetimebound]];
    // List the scenes containing the specified domain.
    [[nodiscard]] std::vector<SceneRef> scenes_for_domain(const std::string& domain) const;
    [[nodiscard]] const SceneRef* scene_by_id(const std::string& id) const [[clang::lifetimebound]];

private:
    friend SceneModel create_scene_model(std::vector<SceneRef> scenes);
    std::vector<SceneRef> scenes_;
    lapilli::OrderedMap<std::string, std::size_t> by_id_;
    lapilli::OrderedMap<std::string, std::vector<std::size_t>> by_domain_;
};

// Build forward and reverse lookups for a set of scenes.
[[nodiscard]] SceneModel create_scene_model(std::vector<SceneRef> scenes);
// Provide a search model for projects without recorded scenes.
[[nodiscard]] SceneModel empty_scene_model();
// Collapse repeated phase ids to a single scene per signature.
[[nodiscard]] std::vector<SceneRef> scenes_from_phase_signatures(
    std::span<const dynamic::PhaseSignature> signatures);
// Derive scene references from the recent window of a recording or live trace.
[[nodiscard]] Expected<std::vector<SceneRef>, dynamic::TraceError> scenes_from_trace(
    const dynamic::TraceSource& trace, double window_n = 512);
// Index the scenes derived from a trace window for use by integral search.
[[nodiscard]] Expected<SceneModel, dynamic::TraceError> scene_model_from_trace(
    const dynamic::TraceSource& trace, double window_n = 512);

} // namespace anatomia::integral
