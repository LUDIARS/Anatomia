#pragma once
#include "domains/authoring/store.hpp"
#include "domains/core/ontology.hpp"

#include <array>

namespace anatomia::domains::authoring {
// Collapse whitespace, then limit the prompt excerpt by UTF-16 code units.
[[nodiscard]] std::string excerpt(const std::string& input, long long limit = 700);
// Convert draft fields with JavaScript String semantics, including nested arrays.
[[nodiscard]] std::string text_value(const Json& value);
inline constexpr auto kFieldNames = std::to_array<std::string_view>(
    {"description", "presetRules", "templateRules", "cardTemplate", "membership"});
// Decode a data-only DomainDef without loading any plugins. Migration uses the legacy envelope.
[[nodiscard]] AuthoringResult<EditableDomainDef> decode_document(const Json& value,
                                                                 bool legacy = false);
// Preserve key order and additional authored properties in data-only documents.
[[nodiscard]] Json definition_json(const DomainDef& definition);
// Add provenance and field locks without discarding the original definition.
[[nodiscard]] Json editable_json(const EditableDomainDef& definition);
// UTC timestamp with three fractional digits as in Date.toISOString.
[[nodiscard]] std::string timestamp();
// Share one diagnostic type across parsing and storage.
[[nodiscard]] Unexpected<AuthoringFailure> failure(AuthoringError code, std::string message);
} // namespace anatomia::domains::authoring
