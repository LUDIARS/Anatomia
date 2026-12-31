#include "domains/program/diagnose.hpp"

#include "common/js/node_path.hpp"
#include "domains/program/classify.hpp"
#include "domains/program/config.hpp"
#include "domains/program/derive.hpp"
#include "domains/program/support.hpp"
#include "knowledge/base/identity.hpp"
#include "modules/build.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <set>

namespace anatomia::domains {
namespace {
#ifdef _WIN32
namespace paths = node_path::win32;
#else
namespace paths = node_path::posix;
#endif
using Names = std::vector<std::string>;
void summarize(ProgramDomainDiagnosis& result, const ProgramDomainInputs& inputs,
               const std::vector<ClassifiedModule>& classified) {
    std::map<std::string, std::size_t> counts;
    std::map<std::string, std::set<std::string, lapilli::text::JsLess>> files;
    for (const auto& symbol : inputs.symbols) {
        ++counts[symbol.module_id];
        files[symbol.module_id].insert(symbol.path);
    }
    const auto paths_of = [&](const std::string& id) {
        const auto& set = files[id];
        return Names(set.begin(), set.end());
    };
    for (const auto& item : classified) {
        const auto& id = item.module->id;
        result.modules.push_back({id, item.layer, item.source, counts[id], paths_of(id)});
    }
    std::size_t total = 0;
    for (const auto& diagnostic : result.graph.diagnostics) {
        auto sample = diagnostic.symbol_ids;
        if (sample.size() > 3) sample.resize(3);
        result.unclassified.push_back({diagnostic.module_id, diagnostic.symbol_ids.size(),
                                       paths_of(diagnostic.module_id), std::move(sample)});
        total += diagnostic.symbol_ids.size();
    }
    lapilli::OrderedMap<std::string, ProgramLayerSummary> summaries;
    for (const auto& item : result.graph.domains) {
        if (!summaries.has(item.layer)) summaries.set(item.layer, {item.layer, 0, 0, 0});
        auto& row = *summaries.get(item.layer);
        ++row.domain_count;
        row.module_count += item.module_ids.size();
        row.symbol_count += item.code_symbol_ids.size();
    }
    for (const auto& [layer, row] : summaries) result.layers.push_back(row);
    std::ranges::stable_sort(result.layers, program::before, &ProgramLayerSummary::layer);
    result.totals = {inputs.modules.size(), inputs.symbols.size(), result.graph.domains.size(),
                     result.unclassified.size(), total};
}
} // namespace
ProgramDomainInputs build_program_domain_inputs(std::string_view repo,
                                                std::span<const FunctionNode> functions) {
    std::vector<FunctionNode> relative(functions.begin(), functions.end());
    for (auto& fn : relative) {
        const auto path = paths::relative(repo, fn.source_range.file_path);
        if (!path) throw std::invalid_argument(std::string{node_path::to_string(path.error())});
        fn.source_range.file_path = program::normalized(*path);
    }
    ProgramDomainInputs result;
    result.modules = modules::build_modules(relative);
    std::map<std::string, std::string> by_anchor;
    for (const auto& module : result.modules)
        for (const auto& anchor : module.anchors) by_anchor[anchor.value] = module.id;
    for (const auto& fn : relative) {
        if (!fn.id || fn.id->value.empty()) continue;
        const auto found = by_anchor.find(fn.id->value);
        if (found != by_anchor.end() && !found->second.empty())
            result.symbols.push_back(
                {fn.id->value, found->second, fn.source_range.file_path, {}, {}});
    }
    return result;
}
ProgramDomainResult<ProgramDomainDiagnosis> diagnose_program_domains(
    const ProgramDiagnosisView& input) noexcept {
    try {
        ProgramDomainDiagnosis result;
        result.repo_path = input.repo_path;
        if (input.config) {
            result.config = *input.config;
            result.config_present = !input.config->layers.empty();
        } else {
            auto loaded = load_program_domain_config_with_presence(input.repo_path);
            if (!loaded) return Unexpected{loaded.error()};
            result.config = std::move(loaded->config);
            result.config_present = loaded->present;
        }
        const auto inventory = build_program_domain_inputs(input.repo_path, input.functions);
        const auto classified =
            classify_program_modules(inventory.modules, inventory.symbols, result.config);
        if (!classified) return Unexpected{classified.error()};
        const auto project =
            knowledge::normalize_id_segment(paths::basename(input.repo_path), "project");
        if (!project) return program::failure(std::string{knowledge::to_string(project.error())});
        auto graph = derive_program_domains({*project, input.source_revision.value_or("diagnose"),
                                             inventory.modules, inventory.symbols, result.config});
        if (!graph) return Unexpected{graph.error()};
        result.graph = std::move(*graph);
        summarize(result, inventory, *classified);
        return result;
    } catch (const std::exception& ex) {
        return program::failure(ex.what());
    }
}
} // namespace anatomia::domains
