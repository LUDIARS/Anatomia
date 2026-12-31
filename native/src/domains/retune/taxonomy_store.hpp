#pragma once

#include "common/types.hpp"
#include "domains/retune/error.hpp"
#include "domains/retune/register.hpp"
#include "domains/retune/types.hpp"

#include <optional>
#include <string_view>

namespace anatomia::domains::retune {

// Unlike load_taxonomy_resolver, authoritative reads report reserved domain names.
[[nodiscard]] Expected<std::optional<Taxonomy>, RetuneDiagnostic> load_taxonomy(
    std::string_view repo_path, std::string_view project) noexcept;
// The same document as written, including fields that the typed form does not model. Panels print
// it.
[[nodiscard]] Expected<std::optional<Json>, RetuneDiagnostic> load_taxonomy_document(
    std::string_view repo_path, std::string_view project) noexcept;
// Persist edits and regenerate the derived ontology and feature document.
[[nodiscard]] Expected<RegisterResult, RetuneDiagnostic> save_taxonomy(std::string_view repo_path,
                                                                       const Taxonomy& taxonomy);

} // namespace anatomia::domains::retune
