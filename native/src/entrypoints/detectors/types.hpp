// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "entrypoints/symbols.hpp"
#include "entrypoints/types.hpp"
#include "screens/types.hpp"

#include <lapilli/ordered.hpp>

#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace anatomia::project {
struct ProjectProfile;
} // namespace anatomia::project

namespace anatomia::entrypoints {

// Package fields used to identify command and process entry files.
struct PackageManifest {
    using Fields = lapilli::OrderedMap<std::string, std::string>;
    std::optional<std::string> main;
    std::optional<std::variant<std::string, Fields>> bin;
    std::optional<Fields> scripts;
};

// All references and pointers are borrowed for one synchronous detector pass.
// The caller owns the index, source snapshot, configuration and optional metadata.
struct DetectorInput {
    std::string repo_path;
    const EntryPointConfig& config;
    const SymbolIndex& symbols;
    const lapilli::OrderedMap<std::string, std::string>& sources;
    const std::vector<FileNode>& files;
    const screens::ScreenGraph& screens;
    const project::ProjectProfile* project_profile = nullptr;
    const PackageManifest* package_manifest = nullptr;
};

using DetectorResult = Expected<std::vector<EntryPointSeed>, EntryPointFailure>;
using Detector = DetectorResult (*)(const DetectorInput&);

} // namespace anatomia::entrypoints
