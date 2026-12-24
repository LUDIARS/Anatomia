// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"
#include "entrypoints/detectors/types.hpp"
#include "entrypoints/symbols.hpp"
#include "entrypoints/types.hpp"
#include "screens/types.hpp"

#include <span>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::entrypoints {

// Optional precomputed inputs are borrowed. The caller retains ownership through the call.
struct DetectEntryPointsOptions {
    const screens::ScreenGraph* screens = nullptr;
    const EntryPointConfig* config = nullptr;
};

// Merge detector evidence for the same stable symbol anchor.
[[nodiscard]] std::vector<EntryPoint> fold_seeds(std::span<const EntryPointSeed> seeds,
                                                 const SymbolIndex& index);
// Run entry detection with optional precomputed screens and configuration.
[[nodiscard]] Expected<EntryPointManifest, EntryPointFailure> detect_entry_points(
    const core::AnalysisContext& ctx,
    const DetectEntryPointsOptions& options = DetectEntryPointsOptions{});
// Apply the detector roster and preserve diagnostics from configuration loading.
[[nodiscard]] Expected<EntryPointManifest, EntryPointFailure> build_entry_point_manifest(
    const DetectorInput& input, std::span<const EntryPointDiagnostic> prior_diagnostics =
                                    std::span<const EntryPointDiagnostic>{});

} // namespace anatomia::entrypoints
