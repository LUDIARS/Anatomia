#include "web_cache/scene_modules.hpp"

#include "core/analyze.hpp"
#include "domains/view/view_modules.hpp"
#include "integral/scene.hpp"
#include "web_cache/json.hpp"
#include "web_cache/module_access.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <set>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace anatomia::web_cache {
namespace {
using Detections = std::span<const domains::DetectionResult>;
using DomainNames = std::unordered_map<std::string, std::set<std::string, lapilli::text::JsLess>>;

// The domains that own at least one function of each module.
DomainNames domains_by_module(Detections domains, const modules::ModuleIndex& index) {
    DomainNames result;
    for (const auto& domain : domains)
        for (const auto& anchor : domain.implementors)
            if (const auto* module = index.get(anchor)) result[*module].insert(domain.domain);
    return result;
}

// The violations of one domain that touch each module.
std::unordered_map<std::string, std::size_t> violations_by_module(
    const domains::DetectionResult& domain, const modules::ModuleIndex& index) {
    std::unordered_map<std::string, std::size_t> counts;
    for (const auto& violation : domain.violations) {
        std::unordered_set<std::string> touched;
        for (const auto& anchor : violation.anchors)
            if (const auto* module = index.get(anchor)) touched.insert(*module);
        for (const auto& module : touched) ++counts[module];
    }
    return counts;
}

Json encode_slice(const domains::DetectionResult& domain, const domains::DomainModules& by_domain,
                  const modules::ModuleIndex& index,
                  const std::unordered_map<std::string, Json>& accesses) {
    const auto violations = violations_by_module(domain, index);
    auto rows = Json::array();
    if (const auto* refs = by_domain.get(domain.domain)) {
        for (const auto& ref : *refs) {
            const auto violated = violations.find(ref.module_id);
            const auto reached = accesses.find(ref.module_id);
            rows.push_back(
                {{"moduleId", ref.module_id},
                 {"label", ref.label},
                 {"functionCount", ref.module_anchors},
                 {"domainFunctionCount", ref.domain_anchors},
                 {"cohesion", nullable(ref.cohesion)},
                 {"violationCount", violated == violations.end() ? 0 : violated->second},
                 {"accesses", reached == accesses.end() ? Json::array() : reached->second}});
        }
    }
    return {{"domain", domain.domain},
            {"conforms", domain.conforms},
            {"violationCount", domain.violations.size()},
            {"modules", std::move(rows)}};
}
} // namespace

Json build_scene_modules(const core::AnalysisContext& ctx,
                         const modules::ModuleEvaluation& evaluation,
                         const modules::ModuleIndex& index, const integral::SceneModel& scenes) {
    const auto domains = ctx.domains ? Detections{*ctx.domains} : Detections{};
    std::unordered_map<std::string, std::string> labels;
    for (const auto& module : evaluation.modules) labels.insert_or_assign(module.id, module.label);
    const auto owners = domains_by_module(domains, index);
    const ModuleMeta meta{[&](const std::string& id) {
                              const auto found = labels.find(id);
                              return found == labels.end() ? id : found->second;
                          },
                          [&](const std::string& id) {
                              const auto found = owners.find(id);
                              if (found == owners.end()) return std::vector<std::string>{};
                              return std::vector<std::string>{found->second.begin(),
                                                              found->second.end()};
                          }};
    const auto accesses = compute_module_accesses(ctx.graph, index, meta);
    const auto by_domain = domains::build_domain_modules(domains, evaluation);
    std::unordered_map<std::string, Json> slices;
    for (const auto& domain : domains)
        if (!domain.implementors.empty())
            slices.insert_or_assign(domain.domain,
                                    encode_slice(domain, by_domain, index, accesses));
    auto rows = Json::array();
    for (const auto& scene : scenes.scenes()) {
        auto active = Json::array();
        for (const auto& name : scene.domains)
            if (const auto slice = slices.find(name); slice != slices.end())
                active.push_back(slice->second);
        Json row = {{"id", scene.id}};
        if (scene.label) row["label"] = *scene.label;
        row["domains"] = scene.domains;
        row["domainSlices"] = std::move(active);
        rows.push_back(std::move(row));
    }
    return {{"hasScenes", !rows.empty()}, {"scenes", rows}};
}

} // namespace anatomia::web_cache
