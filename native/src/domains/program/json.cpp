#include "domains/program/json.hpp"

#include <array>

namespace anatomia::domains {
namespace {
constexpr auto kSources =
    std::to_array<std::string_view>({"builtin", "config", "framework", "heuristic"});

Json encode(const ProgramDomainConfig& config) {
    auto layers = Json::array();
    for (const auto& rule : config.layers)
        layers.push_back(rule.declared ? *rule.declared
                                       : Json{{"glob", rule.glob}, {"layer", rule.layer}});
    Json row{{"layers", std::move(layers)},
             {"mergeCouplingThreshold", config.merge_coupling_threshold}};
    if (config.order) row["order"] = *config.order;
    if (config.allow) {
        auto allow = Json::object();
        for (const auto& [layer, targets] : *config.allow) allow[layer] = targets;
        row["allow"] = std::move(allow);
    }
    return row;
}

Json encode(const ProgramDomainDiagnosis::Totals& totals) {
    return {{"modules", totals.modules},
            {"symbols", totals.symbols},
            {"domains", totals.domains},
            {"unclassifiedModules", totals.unclassified_modules},
            {"unclassifiedSymbols", totals.unclassified_symbols}};
}

Json encode(const ProgramModuleClassification& module) {
    Json row{{"moduleId", module.module_id}};
    row["layer"] = module.layer ? Json(*module.layer) : Json(nullptr);
    row["source"] =
        module.source ? Json(kSources.at(static_cast<std::size_t>(*module.source))) : Json(nullptr);
    row["symbolCount"] = module.symbol_count;
    row["files"] = module.files;
    return row;
}

Json unclassified_modules(const ProgramDomainDiagnosis& diagnosis) {
    auto rows = Json::array();
    for (const auto& item : diagnosis.unclassified)
        rows.push_back({{"moduleId", item.module_id},
                        {"reason", ProgramUnclassifiedModule::kReason},
                        {"symbolCount", item.symbol_count},
                        {"files", item.files},
                        {"sampleSymbolIds", item.sample_symbol_ids}});
    return rows;
}
} // namespace

Json encode(const ProgramDomainDiagnosis& diagnosis) {
    auto layers = Json::array();
    for (const auto& item : diagnosis.layers)
        layers.push_back({{"layer", item.layer},
                          {"domainCount", item.domain_count},
                          {"moduleCount", item.module_count},
                          {"symbolCount", item.symbol_count}});
    auto modules = Json::array();
    for (const auto& item : diagnosis.modules) modules.push_back(encode(item));
    return {{"repoPath", diagnosis.repo_path},
            {"config", encode(diagnosis.config)},
            {"configPresent", diagnosis.config_present},
            {"layers", std::move(layers)},
            {"modules", std::move(modules)},
            {"unclassified", unclassified_modules(diagnosis)},
            {"totals", encode(diagnosis.totals)}};
}

Json encode_unclassified(const ProgramDomainDiagnosis& diagnosis) {
    return {{"repoPath", diagnosis.repo_path},
            {"configPresent", diagnosis.config_present},
            {"totals", encode(diagnosis.totals)},
            {"unclassified", unclassified_modules(diagnosis)}};
}

} // namespace anatomia::domains
