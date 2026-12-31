// @spec domains サブコマンド
#include "domains/authoring/suggest.hpp"

#include "domains/authoring/document.hpp"

#include <algorithm>
#include <exception>

namespace anatomia::domains {
namespace {
AuthoringResult<std::vector<DomainDraft>> all_drafts(const DraftInputs& inputs, bool no_llm) {
    if (no_llm) return seed_drafts_from_structure(inputs);
    return authoring::failure(AuthoringError::Model, "native ではまだ");
}
} // namespace

AuthoringResult<std::vector<DomainDraft>> suggest_domain_drafts(
    const DraftInputs& inputs, const SuggestOptions& options) noexcept {
    try {
        auto drafts = all_drafts(inputs, options.no_llm);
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
