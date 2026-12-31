#pragma once

#include "entrypoints/types.hpp"
#include "knowledge/entrypoint/types.hpp"
#include "knowledge/scene/types.hpp"

#include <array>
#include <stdexcept>

namespace anatomia::knowledge::detail {

// Parse a bounded UTF-8 file using the same JSON decoder as the log.
[[nodiscard]] Json manifest_json(std::string_view bytes);
// Reject negative and nonintegral fields before assigning unsigned source coordinates.
[[nodiscard]] std::size_t manifest_index(const Json& value);
// Extract an optional string without conflating an empty string and a missing field.
[[nodiscard]] std::optional<std::string> optional_text(const Json& value, std::string_view key);
// Only the enumerators with stable wire names are representable in G1.
template <class E, std::size_t Count>
[[nodiscard]] E manifest_enum(const Json& value, const std::array<std::string_view, Count>& names) {
    const auto& key = value.get_ref<const std::string&>();
    for (std::size_t i = 0; i < Count; ++i)
        if (key == names[i]) return static_cast<E>(i);
    throw std::invalid_argument("unknown manifest value: " + key);
}
// Use identical class and detector spellings in log records and projections.
[[nodiscard]] Json entry_summary_json(const entrypoints::EntryPointSummary& summary);
// Read an immutable graph snapshot after validating the top-level envelope.
[[nodiscard]] EntryPointGraphManifest decode_entry_manifest(const Json& value);
// Build the graph artifact under its original manifest keys.
[[nodiscard]] Json entry_manifest_json(const EntryPointGraphManifest& value);
// Share the evidence and scene encodings used for both fingerprints and artifacts.
[[nodiscard]] Json source_anchor_json(const SceneSourceAnchor& source);
// Encode an entire canonical scene with resolved relationships.
[[nodiscard]] Json scene_json(const CanonicalScene& scene);
// Convert the schema version and nested scene records to the public model.
[[nodiscard]] SceneManifest decode_scene_manifest(const Json& value);
// Serialize the complete projected scene inventory.
[[nodiscard]] Json scene_manifest_json(const SceneManifest& value);
// Return the spelling used in Markdown and the JSON manifest.
[[nodiscard]] std::string_view scene_origin_name(SceneDefinitionOrigin value);
// Return the identity basis shared by inventory and projection.
[[nodiscard]] std::string_view identity_basis_name(SceneIdentity::Basis value);
} // namespace anatomia::knowledge::detail
