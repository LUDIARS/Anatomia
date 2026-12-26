#include "domains/program/derive.hpp"

#include "domains/program/classify.hpp"
#include "domains/program/support.hpp"
#include "knowledge/base/identity.hpp"
#include "knowledge/canonical_json.hpp"
#include "modules/types.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <numeric>

namespace anatomia::domains {
namespace {
using Names = std::vector<std::string>;
using Input = ProgramDomainDerivationView;
using Group = std::map<std::string, Names>;
Json config_record(const ProgramDomainConfig& config) {
    auto layers = Json::array();
    for (const auto& rule : config.layers)
        layers.push_back({{"glob", rule.glob}, {"layer", rule.layer}});
    Json value = {{"layers", layers}, {"mergeCouplingThreshold", config.merge_coupling_threshold}};
    if (config.order) value["order"] = *config.order;
    if (config.allow) {
        value["allow"] = Json::object();
        for (const auto& [layer, targets] : *config.allow) value["allow"][layer] = targets;
    }
    return value;
}
Json symbol_record(const ProgramSymbol& symbol) {
    Json row = {{"id", symbol.id}, {"moduleId", symbol.module_id}, {"path", symbol.path}};
    if (symbol.framework_layer) row["frameworkLayer"] = *symbol.framework_layer;
    if (symbol.dependencies) {
        row["dependencies"] = Json::array();
        for (const auto dep : *symbol.dependencies)
            row["dependencies"].push_back(dep == ProgramSymbol::Dependency::Ui ? "ui"
                                                                               : "persistence");
    }
    return row;
}
ProgramDomainResult<std::string> fingerprint(const Input& input) {
    auto modules = Json::array();
    for (const auto& module : input.modules) {
        Names anchors;
        for (const auto& anchor : module.anchors) anchors.push_back(anchor.value);
        modules.push_back(
            {{"id", module.id},
             {"kind", module.kind == modules::ModuleGranularity::Dir ? "dir" : "class"},
             {"label", module.label},
             {"anchors", anchors},
             {"files", module.files}});
    }
    auto symbols = Json::array();
    for (const auto& symbol : input.symbols) symbols.push_back(symbol_record(symbol));
    std::vector<std::pair<std::string, double>> entries;
    if (input.coupling)
        for (const auto& [key, weight] : *input.coupling) entries.emplace_back(key, weight);
    std::ranges::stable_sort(entries, lapilli::text::JsLess{}, [](const auto& pair) {
        return pair.first + "," + lapilli::json::stringify(pair.second);
    });
    const auto bytes = knowledge::canonical_json({{"config", config_record(input.config)},
                                                  {"modules", modules},
                                                  {"symbols", symbols},
                                                  {"coupling", entries}});
    if (!bytes) return program::failure(bytes.error().message, ProgramDomainError::Digest);
    return "sha256:" + lapilli::crypto::sha256_hex(*bytes);
}
std::string parent(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? "." : path.substr(0, slash);
}
bool connected(const Input& input, const std::string& a, const std::string& b) {
    if (parent(a) != parent(b) && !a.starts_with(b + "/") && !b.starts_with(a + "/")) return false;
    const auto key = lapilli::text::js_compare(a, b) < 0 ? a + '\0' + b : b + '\0' + a;
    const auto* strength = input.coupling ? input.coupling->get(key) : nullptr;
    return (strength ? *strength : 0) >= input.config.merge_coupling_threshold;
}
std::vector<Names> components(const Input& input, const Names& modules) {
    std::vector<std::size_t> roots(modules.size());
    std::iota(roots.begin(), roots.end(), std::size_t{0});
    const auto find = [&](std::size_t i) {
        while (roots.at(i) != i) {
            roots.at(i) = roots.at(roots.at(i));
            i = roots.at(i);
        }
        return i;
    };
    for (std::size_t i = 0; i < modules.size(); ++i)
        for (auto j = i + 1; j < modules.size(); ++j)
            if (connected(input, modules.at(i), modules.at(j))) roots.at(find(i)) = find(j);
    std::map<std::size_t, std::size_t> ids;
    std::vector<Names> result;
    for (std::size_t i = 0; i < modules.size(); ++i) {
        const auto [it, added] = ids.emplace(find(i), result.size());
        if (added) result.emplace_back();
        result.at(it->second).push_back(modules.at(i));
    }
    return result;
}
ProgramDomainResult<ProgramDomain> domain(const Input& input, const std::string& layer,
                                          Names modules, Group& symbols) {
    std::ranges::sort(modules, lapilli::text::JsLess{});
    Names code;
    auto key = layer;
    for (const auto& module : modules) {
        key += '\0';
        key += module;
        const auto& ids = symbols[module];
        code.insert(code.end(), ids.begin(), ids.end());
    }
    std::ranges::sort(code, lapilli::text::JsLess{});
    auto id = knowledge::program_domain_entity_id(input.project_id, key);
    if (!id)
        return program::failure(std::string{knowledge::to_string(id.error())},
                                ProgramDomainError::Digest);
    return ProgramDomain{std::move(*id), layer, std::move(modules), std::move(code)};
}
} // namespace
ProgramDomainResult<ProgramDomainGraph> derive_program_domains(
    const ProgramDomainDerivationView& input) {
    try {
        const auto classified =
            classify_program_modules(input.modules, input.symbols, input.config);
        if (!classified) return Unexpected{classified.error()};
        Group symbols, groups;
        Names layers;
        for (const auto& symbol : input.symbols) symbols[symbol.module_id].push_back(symbol.id);
        ProgramDomainGraph graph{
            std::string{input.project_id}, std::string{input.source_revision}, {}, {}, {}};
        for (const auto& item : *classified) {
            if (!item.layer) {
                auto ids = symbols[item.module->id];
                std::ranges::sort(ids, lapilli::text::JsLess{});
                graph.diagnostics.push_back({item.module->id, std::move(ids)});
            } else if (!item.layer->empty()) {
                if (!groups.contains(*item.layer)) layers.push_back(*item.layer);
                groups[*item.layer].push_back(item.module->id);
            }
        }
        std::ranges::stable_sort(layers, program::before);
        for (const auto& layer : layers)
            for (auto& group : components(input, groups[layer])) {
                auto item = domain(input, layer, std::move(group), symbols);
                if (!item) return Unexpected{item.error()};
                graph.domains.push_back(std::move(*item));
            }
        std::ranges::stable_sort(graph.domains, program::before, &ProgramDomain::id);
        auto stamp = fingerprint(input);
        if (!stamp) return Unexpected{stamp.error()};
        graph.definition_fingerprint = std::move(*stamp);
        return graph;
    } catch (const std::exception& ex) {
        return program::failure(ex.what(), ProgramDomainError::Digest);
    }
}
} // namespace anatomia::domains
