#pragma once

#include "entrypoints/derive.hpp"

namespace anatomia::entrypoints::detail {
// Encode this closed schema in canonical key order for the entry definition hash.
[[nodiscard]] Expected<std::string, EntryPointFailure> definition_fingerprint(
    const EntryPointManifest& manifest);
} // namespace anatomia::entrypoints::detail
