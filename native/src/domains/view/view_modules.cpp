#include "domains/view/view_modules.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <unordered_map>
#include <utility>

namespace anatomia::domains {

Json encode(const DomainModuleRef& ref) {
    return {{"moduleId", ref.module_id},
            {"label", ref.label},
            {"cohesion", ref.cohesion ? Json(*ref.cohesion) : Json(nullptr)},
            {"domainAnchors", ref.domain_anchors},
            {"moduleAnchors", ref.module_anchors}};
}

DomainModules build_domain_modules(std::span<const DetectionResult> domains,
                                   const modules::ModuleEvaluation& evaluation) {
    std::unordered_map<std::string, const modules::ModuleUnit*> module_of;
    for (const auto& module : evaluation.modules)
        for (const auto& anchor : module.anchors) module_of.insert_or_assign(anchor.value, &module);
    std::unordered_map<std::string, double> cohesion;
    for (const auto& item : evaluation.cohesion)
        cohesion.insert_or_assign(item.module_id, item.cohesion);

    DomainModules result;
    for (const auto& domain : semantic_detection_results(domains)) {
        if (domain.implementors.empty()) continue;
        lapilli::OrderedMap<std::string, DomainModuleRef> refs;
        for (const auto& anchor : domain.implementors) {
            const auto found = module_of.find(anchor.value);
            if (found == module_of.end()) continue;
            const auto& module = *found->second;
            if (auto* known = refs.get(module.id)) {
                ++known->domain_anchors;
                continue;
            }
            DomainModuleRef ref{module.id, module.label, std::nullopt, 1, module.anchors.size()};
            if (const auto score = cohesion.find(module.id); score != cohesion.end())
                ref.cohesion = score->second;
            refs.set(module.id, std::move(ref));
        }
        std::vector<DomainModuleRef> rows;
        rows.reserve(refs.size());
        for (auto& [id, ref] : refs) rows.push_back(std::move(ref));
        std::ranges::stable_sort(rows, [](const DomainModuleRef& a, const DomainModuleRef& b) {
            if (a.domain_anchors != b.domain_anchors) return a.domain_anchors > b.domain_anchors;
            return lapilli::text::js_compare(a.module_id, b.module_id) < 0;
        });
        result.set(domain.domain, std::move(rows));
    }
    return result;
}

} // namespace anatomia::domains
