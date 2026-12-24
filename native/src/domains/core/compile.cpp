#include "domains/core/compile.hpp"

#include "domains/core/assignment.hpp"
#include "domains/core/regex_source.hpp"

#include <format>
#include <iostream>

namespace anatomia::domains {
// Keep the original preset index even when a malformed regular expression is skipped.
Expected<std::vector<Rule>, DomainDiagnostic> compile_domain_rules(const DomainOntology& ontology) {
    std::vector<Rule> result;
    for (const auto& [key, def] : ontology.domains) {
        const auto valid = assert_domain_definition_name(def.name);
        if (!valid) return Unexpected(valid.error());
        std::size_t index = 0;
        for (const auto& config : def.preset_rules) {
            const auto id = std::format("{}/preset#{}", def.name, index++);
            const auto invalid = invalid_regex_params(&config.params);
            for (const auto& entry : invalid)
                std::cerr << "[anatomia/domains] " << id << " を無視しました: " << entry.key
                          << "=\"" << entry.pattern << "\" は正規表現として不正です ("
                          << entry.problem << ")\n";
            if (!invalid.empty()) continue;
            auto predicate = build_preset_predicate(config.preset, config.params);
            if (!predicate) return Unexpected(predicate.error());
            result.push_back({id, RuleScope::Domain, def.description, std::move(*predicate),
                              RuleSeverity::Warn});
        }
    }
    return result;
}
} // namespace anatomia::domains
