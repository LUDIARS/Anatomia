// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/error.hpp"
#include "domains/core/ontology.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::domains {

inline constexpr std::string_view kDetectionCacheVersion = "2";

// Sort domain names by JS code units, preserving the JS key order within each definition.
[[nodiscard]] Expected<std::string, DomainError> hash_ontology(const DomainOntology& ontology);

// Fold file paths, content, ontology and detection version into the shared cache key.
[[nodiscard]] Expected<std::string, DomainError> detection_cache_key(
    std::span<const FileNode> files, const DomainOntology& ontology,
    std::optional<std::string_view> repo_root = std::nullopt);

} // namespace anatomia::domains
