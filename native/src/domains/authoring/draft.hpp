// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/authoring/error.hpp"
#include "domains/authoring/types.hpp"

#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {
class ICacheStore;
} // namespace anatomia::cache

namespace anatomia::domains {

inline constexpr std::string_view kDraftPromptVersion = "3";

// Source clauses and repository paths used to build a reproducible draft prompt.
struct DraftInputs {
    std::vector<SpecClause> spec_clauses;
    std::vector<std::string> file_paths;
};

// Directory size shown in the prompt's module inventory.
struct ModuleFileCount {
    std::string dir;
    std::size_t files = 0;
};

// The shared cache stores JSON. The authoring layer encodes and decodes the list of drafts.
using DraftCache = cache::ICacheStore;
// Match the domains/core/card.hpp completion interface without owning its diagnostic.
struct DomainDiagnostic;
using DraftCompletion = std::function<Expected<std::string, DomainDiagnostic>(std::string_view)>;

// Count files by directory for both prompt generation and local seeding.
[[nodiscard]] std::vector<ModuleFileCount> build_module_map(
    std::span<const std::string> file_paths);
// Render the versioned prompt in stable clause and module order.
[[nodiscard]] std::string assemble_draft_prompt(const DraftInputs& inputs);
// TS returns an empty list on malformed model output.
[[nodiscard]] AuthoringResult<std::vector<DomainDraft>> parse_drafts(
    std::string_view text) noexcept;
// Use the caller's completion callback on a cache miss. The caller owns the optional cache for
// the duration of the call.
[[nodiscard]] AuthoringResult<std::vector<DomainDraft>> synthesize_domain_drafts(
    const DraftInputs& inputs, const DraftCompletion& llm, DraftCache* cache = nullptr,
    std::string_view model_id = "default");
// Build the deterministic starting set from paths when drafting locally.
[[nodiscard]] std::vector<DomainDraft> seed_drafts_from_structure(const DraftInputs& inputs);

} // namespace anatomia::domains
