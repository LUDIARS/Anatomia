// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "knowledge/domain/types.hpp"
#include "knowledge/error.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::knowledge {

// Connect a knowledge symbol to its original analysis anchor.
struct AnalyzedCodeSymbolEvidence : CodeSymbolEvidence {
    std::string anchor_id;
};

// Subset of function metadata required for identity and revision evidence.
struct CodeSymbolSource {
    std::optional<AnchorId> id;
    std::string name;
    std::optional<std::string> signature;
    std::optional<std::string> signature_shape;
    SourceRange source_range;
};

// Derive a project-scoped symbol identity and source fingerprint from analysis.
[[nodiscard]] KnowledgeResult<AnalyzedCodeSymbolEvidence> describe_code_symbol(
    std::string_view project_id, std::string_view project_root, const CodeSymbolSource& node,
    std::string_view source_revision);

} // namespace anatomia::knowledge
