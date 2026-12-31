#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/error.hpp"

#include <string>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::domains {

// One row of the live spec-link panel or its prepared web cache.
struct SpecLinkRow {
    std::string from;
    std::string from_name;
    std::string to;
    std::string clause_heading;
    std::string clause_file;
    double confidence = 0;
    LinkEvidence evidence = LinkEvidence::Explicit;
    bool ratified = false;
};

// Preserve the original anchor and clause ids even when display metadata is unavailable.
[[nodiscard]] Expected<std::vector<SpecLinkRow>, DomainDiagnostic> build_spec_links(
    const anatomia::core::AnalysisContext& context);
// Field order of the panel row in src/domains/spec-links.ts.
[[nodiscard]] Json to_json(const SpecLinkRow& row);

} // namespace anatomia::domains
