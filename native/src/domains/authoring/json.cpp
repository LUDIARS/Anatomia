#include "domains/authoring/json.hpp"

namespace anatomia::domains {

Json encode(const DomainDraft& draft) {
    return {{"name", draft.name},
            {"description", draft.description},
            {"pathPatterns", draft.path_patterns},
            {"namePatterns", draft.name_patterns},
            {"specRefs", draft.spec_refs},
            {"mechanics", draft.mechanics},
            {"rationale", draft.rationale}};
}

Json encode(std::span<const DomainDraft> drafts) {
    auto rows = Json::array();
    for (const auto& draft : drafts) rows.push_back(encode(draft));
    return rows;
}

} // namespace anatomia::domains
