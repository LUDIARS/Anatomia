#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/error.hpp"
#include "domains/core/presets.hpp"
#include "domains/core/template.hpp"

#include <lapilli/ordered.hpp>

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace anatomia::domains {

inline constexpr std::string_view kCommittedOntologyDirRel = "spec/domains";
inline constexpr std::array<std::string_view, 2> kLegacyOntologyDirRels = {
    "spec/data/ontology",
    ".anatomia/domains",
};
inline constexpr std::string_view kBuiltinSelectionFile = "builtins.json";

// The preset selects the shape of its JSON parameter object.
struct ConfiguredPreset {
    PresetId preset;
    Json params;
};

enum class DomainRole { Semantic, Policy };

// A missing role is semantic. Membership grants ownership independently of violations.
struct DomainDef {
    std::string name;
    std::string description;
    std::optional<DomainRole> role;
    std::vector<ConfiguredPreset> preset_rules;
    std::vector<TemplateRule> template_rules;
    std::optional<std::vector<NodeFilter>> membership;
    std::optional<std::string> card_template;
    // Preserve original JSON key order and extra fields used by the detection cache hash.
    std::optional<Json> source_definition;
};

// Replacing a builtin by name retains its position in the JS Map.
struct DomainOntology {
    lapilli::OrderedMap<std::string, DomainDef> domains;
};

enum class BuiltinMode { None, All };
using BuiltinSelection = std::variant<BuiltinMode, std::vector<std::string>>;
inline constexpr BuiltinMode kDefaultBuiltinSelection = BuiltinMode::None;
extern const std::vector<DomainDef> builtin_domains;

// Per-file diagnostic for skipped JSON definitions and every executable definition.
struct OntologySkip {
    std::string file;
    std::string reason;
};

using OntologySkipListener = std::function<void(const OntologySkip&)>;

// Escape control characters in repository-controlled paths and reasons.
void warn_ontology_skip(const OntologySkip& skip);

// Data-only loading is unconditional. skip_invalid controls malformed JSON independently.
struct LoadOntologyOptions {
    bool skip_invalid = false;
    // A std::function constructed from a function pointer cannot throw. Some
    // standard libraries do not declare that constructor noexcept.
    OntologySkipListener on_skip = []() noexcept -> OntologySkipListener {
        return &warn_ontology_skip;
    }();
    std::optional<BuiltinSelection> builtins;
};

// Resolve the committed directory and then legacy locations within the real repository root.
[[nodiscard]] Expected<std::optional<std::string>, DomainDiagnostic> resolve_committed_ontology_dir(
    std::string_view repo_path) noexcept;

// Return selected policies in builtin order, ignoring unknown names.
[[nodiscard]] std::vector<DomainDef> resolve_builtin_selection(const BuiltinSelection& selection);

// Only regular JSON files contribute definitions. Warn on .mjs and .js without reading or
// executing either, even for explicit plugin directories and ANATOMIA_PLUGIN_DIR.
[[nodiscard]] Expected<DomainOntology, DomainDiagnostic> load_ontology(
    std::optional<std::string_view> plugin_dir = std::nullopt,
    const LoadOntologyOptions& options = LoadOntologyOptions{}) noexcept;

} // namespace anatomia::domains
