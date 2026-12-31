#pragma once

#include "common/expected.hpp"

#include <lapilli/json.hpp>
#include <lapilli/ordered.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::modules {
struct ModuleUnit;
} // namespace anatomia::modules

namespace anatomia::domains {

enum class ProgramDomainError : std::uint8_t { InvalidDeclaration, InvalidGlob, Io, Digest };
// Return the stable diagnostic name for a program layer failure.
[[nodiscard]] std::string_view to_string(ProgramDomainError error) noexcept;

// Attach configuration or derivation context to a program layer error.
struct ProgramDomainFailure {
    ProgramDomainError code;
    std::string message;
};
template <class T>
using ProgramDomainResult = Expected<T, ProgramDomainFailure>;

// One path glob and the layer it assigns when it matches.
struct ProgramLayerRule {
    std::string glob;
    std::string layer;
    // The declaration as written in layers.json, which may carry notes and another key order.
    std::shared_ptr<const lapilli::Json> declared{};
};

using LayerPermissions = lapilli::OrderedMap<std::string, std::vector<std::string>>;

// Ordered classification rules, coupling threshold and optional dependency policy.
struct ProgramDomainConfig {
    std::vector<ProgramLayerRule> layers{};
    double merge_coupling_threshold = 1;
    std::optional<std::vector<std::string>> order{};
    std::optional<LayerPermissions> allow{};
};

// Classification facts about one code symbol in a module.
struct ProgramSymbol {
    enum class Dependency { Ui, Persistence };
    std::string id;
    std::string module_id;
    std::string path;
    std::optional<std::string> framework_layer;
    std::optional<std::vector<Dependency>> dependencies;
};

// Identify the symbols left without an applicable layer rule.
struct ProgramDiagnostic {
    static constexpr std::string_view kKind = "unclassified";
    static constexpr std::string_view kReason = "no-layer-rule";
    std::string module_id;
    std::vector<std::string> symbol_ids;
};

// Link the originating module to its selected layer and how it was chosen.
struct ClassifiedModule {
    enum class Source { Builtin, Config, Framework, Heuristic };
    std::shared_ptr<const modules::ModuleUnit> module;
    std::optional<std::string> layer;
    std::optional<Source> source;
};

// Module and symbol membership within a single derived layer.
struct ProgramDomain {
    std::string id;
    std::string layer;
    std::vector<std::string> module_ids;
    std::vector<std::string> code_symbol_ids;
};

// Revision-bound program domains with their unresolved classifications.
struct ProgramDomainGraph {
    static constexpr int kSchemaVersion = 1;
    std::string project_id;
    std::string source_revision;
    std::string definition_fingerprint;
    std::vector<ProgramDomain> domains;
    std::vector<ProgramDiagnostic> diagnostics;
};

} // namespace anatomia::domains
