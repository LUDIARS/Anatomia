// @spec domains サブコマンド
#include "domains/authoring/suggest.hpp"

#include "domains/authoring/document.hpp"

#include <algorithm>
#include <exception>

namespace anatomia::domains {
namespace {
AuthoringResult<std::vector<DomainDraft>> all_drafts(const DraftInputs& inputs,
                                                     const SuggestOptions& options) {
    if (options.no_llm) return seed_drafts_from_structure(inputs);
    if (!options.model) return authoring::failure(AuthoringError::Model, "missing draft model");
    const auto model = options.model();
    if (!model) return Unexpected{model.error()};
    return synthesize_domain_drafts(inputs, model->complete, model->cache.get(), model->id);
}
} // namespace

AuthoringResult<std::vector<DomainDraft>> suggest_domain_drafts(
    const DraftInputs& inputs, const SuggestOptions& options) noexcept {
    try {
        auto drafts = all_drafts(inputs, options);
        if (drafts && !options.only.empty())
            std::erase_if(*drafts, [&](const DomainDraft& draft) {
                return std::ranges::find(options.only, draft.name) == options.only.end();
            });
        return drafts;
    } catch (const std::exception& error) {
        return authoring::failure(AuthoringError::InvalidName, error.what());
    }
}

} // namespace anatomia::domains
