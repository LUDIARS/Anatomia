// Domain: spec-linkage
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "spec/error.hpp"

#include <functional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::spec {

// The injected batch client returns vectors in input order and borrows texts only during the call.
using EmbeddingClient = std::function<Expected<std::vector<std::vector<double>>, SpecDiagnostic>(
    std::span<const std::string>)>;

// Stores embeddings on the caller's clauses and returns links at or above the cosine threshold.
[[nodiscard]] Expected<std::vector<Link>, SpecDiagnostic> find_semantic_links(
    std::span<SpecClause> clauses, std::span<const std::string> code_files,
    const EmbeddingClient& embed_client, double threshold = 0.3);

} // namespace anatomia::spec
