#include "domains/focused_testing/json.hpp"

#include <cstddef>
#include <utility>

namespace anatomia::domains::focused_testing {
namespace {
std::string_view name_of(FocusPriority priority) {
    return kPriorityNames.at(static_cast<std::size_t>(priority));
}

Json risk_names(const std::vector<FocusRisk>& risks) {
    auto names = Json::array();
    for (const auto risk : risks) names.push_back(kRiskNames.at(static_cast<std::size_t>(risk)));
    return names;
}

Json target_json(const FocusedTargetFact& target) {
    auto variables = Json::array();
    for (const auto& variable : target.variables) {
        Json row{
            {"name", variable.name},
            {"kind", variable.kind == FocusedVariableFact::Kind::Parameter ? "parameter" : "field"},
        };
        if (variable.type) row["type"] = *variable.type;
        row["priority"] = name_of(variable.priority);
        variables.push_back(std::move(row));
    }
    return {{"symbol", target.symbol},
            {"file", target.file},
            {"line", target.line},
            {"variables", std::move(variables)}};
}
} // namespace

Json to_json(const FocusedTestingFacts& facts) {
    auto domains = Json::array();
    for (const auto& domain : facts.domains) {
        Json row{{"domain", domain.domain},
                 {"priority", name_of(domain.priority)},
                 {"risks", risk_names(domain.risks)}};
        if (domain.inferred_risks) row["inferredRisks"] = risk_names(*domain.inferred_risks);
        if (domain.rationale) row["rationale"] = *domain.rationale;
        auto targets = Json::array();
        for (const auto& target : domain.targets) targets.push_back(target_json(target));
        row["targets"] = std::move(targets);
        domains.push_back(std::move(row));
    }
    return {{"source", FocusedTestingFacts::kSource}, {"domains", std::move(domains)}};
}

} // namespace anatomia::domains::focused_testing
