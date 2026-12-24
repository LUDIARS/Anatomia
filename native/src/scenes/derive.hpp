// Domain: domain-modeling
#pragma once

#include "scenes/error.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::screens {
struct ScreenGraph;
enum class ScreenKind;
enum class ScreenStack;
} // namespace anatomia::screens

namespace anatomia::scenes {

// Retain direct domain membership separately from the reachability closure.
struct DerivedScene {
    std::string id;
    std::optional<std::string> label;
    std::vector<std::string> domains;
    std::string file;
    screens::ScreenKind kind{};
    screens::ScreenStack stack{};
    std::optional<std::string> route;
    std::vector<std::string> direct_domains;
    std::size_t entry_functions = 0;
    std::size_t reached_functions = 0;
    std::vector<std::string> transitions;
};

// Bundle per-screen results with counts of transitions and domain coverage.
struct DerivedSceneGraph {
    struct Summary {
        std::size_t total = 0;
        std::size_t with_entries = 0;
        std::size_t transitions = 0;
        std::size_t domains_covered = 0;
    };
    static constexpr int kVersion = 1;
    std::vector<DerivedScene> scenes;
    Summary summary;
};

// An absent limit permits traversal to the full reachable closure.
struct DeriveOptions {
    std::optional<double> max_depth;
};

// Follow calls from detected screens and resolve transitions to stable scene IDs.
[[nodiscard]] SceneResult<DerivedSceneGraph> derive_scenes(
    const core::AnalysisContext& ctx, const screens::ScreenGraph& screen_graph,
    const DeriveOptions& options = DeriveOptions{});

} // namespace anatomia::scenes
