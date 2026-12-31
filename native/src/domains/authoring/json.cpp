#include "domains/authoring/json.hpp"

#include "domains/authoring/document.hpp"

namespace anatomia::domains {

Json to_json(const DomainDraft& draft) {
    return {{"name", draft.name},
            {"description", draft.description},
            {"pathPatterns", draft.path_patterns},
            {"namePatterns", draft.name_patterns},
            {"specRefs", draft.spec_refs},
            {"mechanics", draft.mechanics},
            {"rationale", draft.rationale}};
}

Json to_json(const EditableDomainDef& definition) { return authoring::editable_json(definition); }

} // namespace anatomia::domains
