// Domain: domain-modeling
#pragma once

#include "domains/retune/error.hpp"
#include "domains/retune/types.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains::retune {

// Reuse the committed ontology directory owned by the ontology loader.
extern const std::string_view ontology_dir_rel;

// List written relative paths and the absolute ontology directory.
struct RegisterResult {
    std::vector<std::string> written;
    std::string ontology_dir;
};

// Render the human-readable feature document in taxonomy order.
[[nodiscard]] std::string render_taxonomy_md(const Taxonomy& taxonomy);
// Validate names before writing definitions, taxonomy data and documentation.
[[nodiscard]] Expected<RegisterResult, RetuneDiagnostic> register_taxonomy(
    std::string_view repo_path, const Taxonomy& taxonomy);

} // namespace anatomia::domains::retune
