#pragma once

#include "common/types.hpp"
#include "domains/core/detect.hpp"
#include "modules/types.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::domains {

// A module that a domain spans, with the domain's share of it.
struct DomainModuleRef {
    std::string module_id;
    std::string label;
    // Cohesion of the whole module, not only of the domain's slice.
    std::optional<double> cohesion;
    std::size_t domain_anchors = 0;
    std::size_t module_anchors = 0;
};
[[nodiscard]] Json encode(const DomainModuleRef& ref);

// Modules by domain name, the domain's largest share first.
using DomainModules = lapilli::OrderedMap<std::string, std::vector<DomainModuleRef>>;
[[nodiscard]] DomainModules build_domain_modules(std::span<const DetectionResult> domains,
                                                 const modules::ModuleEvaluation& evaluation);

} // namespace anatomia::domains
