// @spec feature: PR 差分の一時レビュー（ephemeral PR diff review）
#include "review/business_domains.hpp"

#include "domains/authoring/store.hpp"
#include "domains/core/ontology.hpp"

#include <cstdlib>
#include <utility>

namespace anatomia::review {

std::optional<std::string> operator_domains_dir() {
    const auto* value = std::getenv("ANATOMIA_PLUGIN_DIR");
    if (!value) return std::nullopt;
    return value;
}

ReviewResult<std::vector<domains::EditableDomainDef>> load_business_domains(
    std::string_view repo_path, const std::optional<std::string>& operator_dir) {
    auto dir = operator_dir;
    if (!dir) {
        auto committed = domains::resolve_committed_ontology_dir(repo_path);
        if (!committed)
            return Unexpected{ReviewFailure{ReviewError::Io, committed.error().message}};
        dir = std::move(*committed);
    }
    auto loaded = domains::load_editable_domains(dir ? *dir : domains::domains_dir(repo_path),
                                                 {.skip_invalid = !operator_dir});
    if (!loaded) return Unexpected{ReviewFailure{ReviewError::Input, loaded.error().message}};
    return std::move(*loaded);
}

} // namespace anatomia::review
