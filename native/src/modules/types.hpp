// Domain: domain-modeling
#pragma once

#include "common/types.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace anatomia::modules {

enum class ModuleGranularity { Dir, Class };
using ModuleIndex = lapilli::OrderedMap<AnchorId, std::string>;

// One structural grouping with its member anchors and source files.
struct ModuleUnit {
    std::string id;
    ModuleGranularity kind = ModuleGranularity::Dir;
    std::string label;
    std::vector<AnchorId> anchors;
    std::vector<std::string> files;
};

// Counts and cohesion ratio for a single structural module.
struct ModuleCohesion {
    std::string module_id;
    std::size_t internal_edges = 0;
    std::size_t outgoing_external = 0;
    std::size_t incoming_external = 0;
    double cohesion = 1;
    std::size_t size = 0;
};

// Function tied more strongly to another module than to its own.
struct MisfitFunction {
    AnchorId anchor;
    std::string name;
    std::string home_module;
    std::string attracted_to;
    std::size_t home_ties = 0;
    std::size_t attracted_ties = 0;
};

// Scores, misfits and modularity for one partition at a fixed granularity.
struct ModuleEvaluation {
    ModuleGranularity granularity = ModuleGranularity::Dir;
    std::vector<ModuleUnit> modules;
    std::vector<ModuleCohesion> cohesion;
    std::vector<MisfitFunction> misfits;
    double modularity = 0;
};

} // namespace anatomia::modules
