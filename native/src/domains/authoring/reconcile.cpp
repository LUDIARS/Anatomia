#include "domains/authoring/reconcile.hpp"

#include "domains/authoring/document.hpp"

#include <lapilli/text.hpp>

#include <map>
#include <set>

namespace anatomia::domains {
namespace {
std::set<LockableField> locks(const EditableDomainDef& existing, bool force) {
    if (force) return {};
    std::set<LockableField> result;
    if (existing.locked_fields) {
        for (const auto& item : *existing.locked_fields) {
            if (const auto* key = std::get_if<LockableField>(&item))
                result.insert(*key);
            else
                return {kLockableFields.begin(), kLockableFields.end()};
        }
    } else if (existing.source == DomainSource::Manual)
        return {kLockableFields.begin(), kLockableFields.end()};
    return result;
}
bool replace_field(Json& target, const Json& source, std::string_view key) {
    if (!source.contains(key)) {
        if (!target.contains(key)) return false;
        target.erase(std::string{key});
        return true;
    }
    const bool changed = !target.contains(key) || lapilli::json::stringify(target.at(key)) !=
                                                      lapilli::json::stringify(source.at(key));
    target[key] = source.at(key);
    return changed;
}
} // namespace
AuthoringResult<ReconcileResult> reconcile_drafts(std::span<const EditableDomainDef> existing,
                                                  std::span<const DomainDraft> drafts,
                                                  ReconcileOptions options) {
    ReconcileResult result;
    std::map<std::string, EditableDomainDef, lapilli::text::JsLess> by_name;
    for (const auto& item : existing) {
        if (!item.definition)
            return authoring::failure(AuthoringError::InvalidInput, "missing definition");
        by_name[item.definition->name] = item;
    }
    for (const auto& draft : drafts) {
        auto editable = draft_to_editable_def(draft);
        if (!editable) return Unexpected{editable.error()};
        const auto prior = by_name.find(draft.name);
        if (prior == by_name.end()) {
            by_name[draft.name] = std::move(*editable);
            result.added.push_back(draft.name);
            continue;
        }
        const auto locked = locks(prior->second, options.force);
        if (locked.size() == kLockableFields.size()) {
            result.preserved.push_back(draft.name);
            continue;
        }
        auto merged = authoring::editable_json(prior->second);
        const auto next = authoring::editable_json(*editable);
        bool changed = false;
        for (const auto field : kLockableFields) {
            if (locked.contains(field)) continue;
            const auto key = authoring::kFieldNames.at(static_cast<std::size_t>(field));
            if (replace_field(merged, next, key)) changed = true;
        }
        for (const auto key : {"mechanics", "specRefs", "rationale"})
            replace_field(merged, next, key);
        if (changed) merged["source"] = "reconstructed";
        auto parsed = authoring::decode_document(merged);
        if (!parsed) return Unexpected{parsed.error()};
        prior->second = std::move(*parsed);
        (changed ? result.updated : result.preserved).push_back(draft.name);
    }
    for (auto& [name, item] : by_name) result.merged.push_back(std::move(item));
    return result;
}
} // namespace anatomia::domains
