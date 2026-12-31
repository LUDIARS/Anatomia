#pragma once

#include "modules/types.hpp"
#include "web_cache/types.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace anatomia::graph {
struct CodeGraphQuery;
} // namespace anatomia::graph

namespace anatomia::web_cache {

// Display data of a module that another module reaches.
struct ModuleMeta {
    std::function<std::string(const std::string&)> label_of;
    std::function<std::vector<std::string>(const std::string&)> domains_of;
};

// The modules that each module reaches, as wire rows with the most edges first. An edge whose
// endpoint is in no tracked module does not count.
[[nodiscard]] std::unordered_map<std::string, Json> compute_module_accesses(
    const graph::CodeGraphQuery& graph, const modules::ModuleIndex& index, const ModuleMeta& meta);

} // namespace anatomia::web_cache
