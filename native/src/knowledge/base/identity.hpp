#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace anatomia::knowledge {

// Defined in knowledge/types.hpp by the knowledge graph owner.
enum class KnowledgeNodeKind;

enum class IdentityError : std::uint8_t {
    InvalidProjectId,
    InvalidNativeIdentity,
    InvalidEntityId,
    EmptyAlias,
    EmptyRevision,
    DigestFailed,
    NormalizationFailed,
};

// The spelling of each validation failure is shared with identity.ts.
[[nodiscard]] std::string_view to_string(IdentityError error) noexcept;

// The alias and the revision where it was observed, independent of display changes.
struct EntityAlias {
    std::string entity_id;
    std::string alias;
    std::string revision;
};

// Normalize arbitrary labels with NFKC and the JS lower-case mapping.
[[nodiscard]] Expected<std::string, IdentityError> normalize_id_segment(std::string_view value,
                                                                      std::string_view fallback);

// Validate every slash-delimited segment of a typed identity.
[[nodiscard]] Expected<std::string, IdentityError> stable_entity_id(
    KnowledgeNodeKind kind, std::string_view project_id, std::string_view native_identity);

// Derive a provisional identity from the structural address, preserving its marker.
[[nodiscard]] Expected<std::string, IdentityError> provisional_entity_id(
    KnowledgeNodeKind kind, std::string_view project_id, std::string_view structural_identity);

// Bind an immutable domain key to its project.
[[nodiscard]] Expected<std::string, IdentityError> domain_entity_id(std::string_view project_id,
                                                                  std::string_view immutable_key);

// Use the document's immutable key even when its source path changes.
[[nodiscard]] Expected<std::string, IdentityError> spec_document_entity_id(
    std::string_view project_id, std::string_view immutable_key);

// Bind an immutable clause key independently of revision text.
[[nodiscard]] Expected<std::string, IdentityError> spec_clause_entity_id(
    std::string_view project_id, std::string_view immutable_key);

// Include language, symbol qualification and source identity in the code key.
[[nodiscard]] Expected<std::string, IdentityError> code_symbol_entity_id(
    std::string_view project_id, std::string_view language, std::string_view qualified_symbol,
    std::string_view source_identity);

// Identify a program domain separately from semantic ownership.
[[nodiscard]] Expected<std::string, IdentityError> program_domain_entity_id(
    std::string_view project_id, std::string_view immutable_key);

// Generate an entry point key for one project.
[[nodiscard]] Expected<std::string, IdentityError> entry_point_entity_id(
    std::string_view project_id, std::string_view immutable_key);

// Use the native identity supplied by the scene format.
[[nodiscard]] Expected<std::string, IdentityError> scene_entity_id(std::string_view project_id,
                                                                 std::string_view native_identity);

// Scope the element's native identity to its containing scene.
[[nodiscard]] Expected<std::string, IdentityError> scene_element_entity_id(
    std::string_view project_id, std::string_view scene_id, std::string_view native_identity);

// Test the exact provisional suffix used in the knowledge log.
[[nodiscard]] bool is_provisional_entity_id(std::string_view id) noexcept;

// Validate a typed entity id and trim the alias and revision.
[[nodiscard]] Expected<EntityAlias, IdentityError> entity_alias(std::string_view entity_id,
                                                               std::string_view alias,
                                                               std::string_view revision);

} // namespace anatomia::knowledge
