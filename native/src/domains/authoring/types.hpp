// Domain: domain-modeling
#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace anatomia::domains {
struct DomainDef;
} // namespace anatomia::domains

namespace anatomia::domains {

enum class LockableField { Description, PresetRules, TemplateRules, CardTemplate, Membership };
inline constexpr std::array<LockableField, 5> kLockableFields{
    LockableField::Description, LockableField::PresetRules, LockableField::TemplateRules,
    LockableField::CardTemplate, LockableField::Membership};

// Represents the wildcard lock across every editable field.
struct AllFields {};
enum class DomainSource { SpecDraft, Manual, Reconstructed };

// Keep the ontology definition owned by domains/core. The file format flattens both sets of fields.
struct EditableDomainDef {
    std::shared_ptr<const DomainDef> definition;
    DomainSource source{};
    std::optional<std::vector<std::variant<LockableField, AllFields>>> locked_fields;
    std::optional<std::vector<std::string>> mechanics;
    std::optional<std::vector<std::string>> spec_refs;
    std::optional<std::string> rationale;
    std::optional<std::string> updated_at;
};

// Proposed domain membership and supporting rationale before approval.
struct DomainDraft {
    std::string name;
    std::string description;
    std::vector<std::string> path_patterns;
    std::vector<std::string> name_patterns;
    std::vector<std::string> spec_refs;
    std::vector<std::string> mechanics;
    std::string rationale;
};

// Combined definitions with per-name outcomes for the approval summary.
struct ReconcileResult {
    std::vector<EditableDomainDef> merged;
    std::vector<std::string> added;
    std::vector<std::string> updated;
    std::vector<std::string> preserved;
};

} // namespace anatomia::domains
