// Domain: static-anatomy
#pragma once

#include "entrypoints/detectors/types.hpp"

#include <lapilli/ordered.hpp>

#include <span>
#include <string>

namespace anatomia::entrypoints {

// The optional manifest is borrowed from the caller until this function returns.
[[nodiscard]] lapilli::OrderedSet<std::string> process_entry_files(
    const PackageManifest* manifest, std::span<const std::string> paths);
// Recognize conventional process startup symbols and package entry files.
[[nodiscard]] DetectorResult detect_process_main(const DetectorInput& input);

} // namespace anatomia::entrypoints
