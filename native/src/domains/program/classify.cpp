#include "domains/program/classify.hpp"

#include "domains/program/deps.hpp"
#include "domains/program/layer_paths.hpp"
#include "domains/program/support.hpp"
#include "modules/types.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>

namespace anatomia::domains {
namespace {
using Module = modules::ModuleUnit;
using Source = ClassifiedModule::Source;
using Members = std::vector<const ProgramSymbol*>;
ProgramDomainResult<ClassifiedModule> classify(const Module& module, const Members& members,
                                               const ProgramDomainConfig& config) {
    const auto data = std::make_shared<Module>(module);
    auto paths = module.files;
    if (!members.empty()) {
        paths.clear();
        for (const auto* member : members) paths.push_back(member->path);
    }
    if (!paths.empty() && std::ranges::all_of(paths, is_dependency_artifact_path))
        return ClassifiedModule{data, "infrastructure", Source::Builtin};
    for (const auto& rule : config.layers) {
        for (const auto* member : members) {
            const auto match = layer_glob_matches(rule.glob, member->path);
            if (!match) return Unexpected{match.error()};
            if (*match) return ClassifiedModule{data, rule.layer, Source::Config};
        }
    }
    std::optional<std::string> layer;
    bool ui = false;
    bool persistence = false;
    for (const auto* member : members) {
        const auto& hint = member->framework_layer;
        if (hint && !hint->empty() && (!layer || lapilli::text::js_compare(*hint, *layer) < 0))
            layer = *hint;
        if (member->dependencies)
            for (const auto dep : *member->dependencies) {
                if (dep == ProgramSymbol::Dependency::Ui) ui = true;
                if (dep == ProgramSymbol::Dependency::Persistence) persistence = true;
            }
    }
    if (layer) return ClassifiedModule{data, layer, Source::Framework};
    if (ui || persistence)
        return ClassifiedModule{data, ui ? "presentation" : "infrastructure", Source::Heuristic};
    return ClassifiedModule{data, {}, {}};
}
} // namespace
ProgramDomainResult<std::vector<ClassifiedModule>> classify_program_modules(
    std::span<const modules::ModuleUnit> modules, std::span<const ProgramSymbol> symbols,
    const ProgramDomainConfig& config) {
    try {
        std::map<std::string, Members> members;
        for (const auto& symbol : symbols) members[symbol.module_id].push_back(&symbol);
        std::vector<const Module*> sorted;
        for (const auto& module : modules) sorted.push_back(&module);
        std::ranges::stable_sort(sorted, program::before, &Module::id);
        std::vector<ClassifiedModule> result;
        for (const auto* module : sorted) {
            auto item = classify(*module, members[module->id], config);
            if (!item) return Unexpected{item.error()};
            result.push_back(std::move(*item));
        }
        return result;
    } catch (const std::exception& ex) {
        return program::failure(ex.what());
    }
}
} // namespace anatomia::domains
