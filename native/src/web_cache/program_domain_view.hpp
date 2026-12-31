#pragma once

#include "modules/types.hpp"
#include "web_cache/types.hpp"

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::knowledge {
struct KnowledgeGraph;
} // namespace anatomia::knowledge
namespace anatomia::review {
struct ReviewReport;
} // namespace anatomia::review
namespace anatomia::web {
struct VisData;
} // namespace anatomia::web

namespace anatomia::web_cache {

// What the preparation computed before. The optional inputs only add findings and task links.
struct ProgramDomainInputs {
    const modules::ModuleEvaluation& evaluation;
    const web::VisData& graph;
    const knowledge::DomainCorrespondenceQuery& correspondence;
    const review::ReviewReport* review = nullptr;
    const knowledge::KnowledgeGraph* knowledge_state = nullptr;
};

// The derived program domains with their quality, their dependencies judged by the declared layer
// policy, and the refactoring proposals that follow from both.
[[nodiscard]] CacheResult<ProgramDomainView> build_program_domain_view(
    const core::AnalysisContext& ctx, const ProgramDomainInputs& inputs);

} // namespace anatomia::web_cache
