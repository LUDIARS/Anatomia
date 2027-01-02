#pragma once

#include "common/types.hpp"
#include "domains/program/types.hpp"
#include "modules/types.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {

// Own the module inventory and symbol facts used for a classification pass.
struct ProgramDomainInputs {
    std::vector<modules::ModuleUnit> modules;
    std::vector<ProgramSymbol> symbols;
};

// Per-layer coverage counts for the diagnostics report.
struct ProgramLayerSummary {
    std::string layer;
    std::size_t domain_count = 0;
    std::size_t module_count = 0;
    std::size_t symbol_count = 0;
};

// Explain which source assigned a layer to a module and list its files.
struct ProgramModuleClassification {
    std::string module_id;
    std::optional<std::string> layer;
    std::optional<ClassifiedModule::Source> source;
    std::size_t symbol_count = 0;
    std::vector<std::string> files;
};

// Show example symbols for a module needing a layer rule.
struct ProgramUnclassifiedModule {
    static constexpr std::string_view kReason = ProgramDiagnostic::kReason;
    std::string module_id;
    std::size_t symbol_count = 0;
    std::vector<std::string> files;
    std::vector<std::string> sample_symbol_ids;
};

// Aggregate coverage and provenance with the resulting program graph.
struct ProgramDomainDiagnosis {
    struct Totals {
        std::size_t modules = 0;
        std::size_t symbols = 0;
        std::size_t domains = 0;
        std::size_t unclassified_modules = 0;
        std::size_t unclassified_symbols = 0;
    };
    std::string repo_path;
    ProgramDomainConfig config;
    bool config_present = false;
    std::vector<ProgramLayerSummary> layers;
    std::vector<ProgramModuleClassification> modules;
    std::vector<ProgramUnclassifiedModule> unclassified;
    Totals totals;
    ProgramDomainGraph graph;
};

// Borrow caller-owned functions and optional config until diagnosis returns.
struct ProgramDiagnosisView {
    std::string_view repo_path;
    std::span<const FunctionNode> functions;
    std::optional<std::string_view> source_revision;
    const ProgramDomainConfig* config = nullptr;
};

// Group analyzed functions into the module and symbol inputs for derivation.
[[nodiscard]] ProgramDomainInputs build_program_domain_inputs(
    std::string_view repo_path, std::span<const FunctionNode> functions);
// Explain classification decisions, loading repository settings when no config is supplied.
[[nodiscard]] ProgramDomainResult<ProgramDomainDiagnosis> diagnose_program_domains(
    const ProgramDiagnosisView& input) noexcept;

} // namespace anatomia::domains
