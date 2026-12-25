#pragma once
#include <lapilli/process.hpp>

#include <optional>
#include <string>

namespace anatomia::plugins {
// Resolve the configured directory only. Ontology loading belongs to domains.
[[nodiscard]] std::optional<std::string> resolve_plugin_dir(
    const lapilli::process::EnvList& env = lapilli::process::current_environment());
} // namespace anatomia::plugins
