#pragma once

#include "common/types.hpp"
#include "domains/retune/types.hpp"

#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace anatomia::domains::retune::cases {

// Load a Node-generated reference from this test directory.
inline Json read(const std::string& path) {
    std::ifstream stream(path, std::ios::binary);
    LAPILLI_CHECK(stream.good());
    return lapilli::json::parse(std::string(std::istreambuf_iterator<char>{stream}, {}));
}

// Compare both values and ordered JSON keys.
inline void equal(const Json& actual, const Json& expected) {
    LAPILLI_CHECK_EQ(lapilli::json::stringify(actual), lapilli::json::stringify(expected));
}

// Decode the fixed graph summaries, without estimating any metrics.
inline std::vector<NodeSummary> nodes(const Json& rows) {
    std::vector<NodeSummary> out;
    for (const auto& n : rows) {
        out.push_back({n.at("id"), n.at("name"), n.at("relPath"), n.at("dir"), n.at("cyclomatic"),
                       n.at("fanIn"), n.at("fanOut"), n.at("coupling"), n.at("size")});
    }
    return out;
}

// Project every summary field in the Node key order.
inline Json summaries(const std::vector<NodeSummary>& values) {
    Json rows = Json::array();
    for (const auto& n : values) {
        rows.push_back({{"id", n.id},
                        {"name", n.name},
                        {"relPath", n.rel_path},
                        {"dir", n.dir},
                        {"cyclomatic", n.cyclomatic},
                        {"fanIn", n.fan_in},
                        {"fanOut", n.fan_out},
                        {"coupling", n.coupling},
                        {"size", n.size}});
    }
    return rows;
}

// Project the weighted directory list including representative order.
inline Json directories(const std::vector<DirStat>& values) {
    Json rows = Json::array();
    for (const auto& d : values) {
        rows.push_back({{"dir", d.dir},
                        {"nodeCount", d.node_count},
                        {"totalSize", d.total_size},
                        {"representatives", d.representatives}});
    }
    return rows;
}

// Expose the complete intermediate taxonomy, preserving absent optional fields.
inline Json taxonomy(const Taxonomy& value) {
    Json rows = Json::array();
    for (const auto& domain : value.domains) {
        Json modules = Json::array();
        for (const auto& module : domain.modules) {
            Json row = {{"name", module.name},
                        {"description", module.description},
                        {"paths", module.paths}};
            if (module.names) row["names"] = *module.names;
            modules.push_back(row);
        }
        rows.push_back(
            {{"name", domain.name}, {"description", domain.description}, {"modules", modules}});
    }
    Json result = {{"version", Taxonomy::kVersion},
                   {"project", value.project},
                   {"iterations", value.iterations},
                   {"domains", rows}};
    if (value.unassigned)
        result["unassigned"] = {{"count", value.unassigned->count},
                                {"sample", value.unassigned->sample}};
    return result;
}

// Read the supplied membership and unassigned examples.
inline Taxonomy membership(const Json& input) {
    Taxonomy result;
    result.project = input.at("project").get<std::string>();
    result.iterations = input.at("iterations");
    for (const auto& d : input.at("domains")) {
        auto& domain = result.domains.emplace_back();
        domain.name = d.at("name").get<std::string>();
        domain.description = d.at("description").get<std::string>();
        for (const auto& m : d.at("modules")) {
            ModulePlan module{m.at("name"), m.at("description"), m.at("paths"), std::nullopt};
            if (m.contains("names")) module.names = m.at("names").get<std::vector<std::string>>();
            domain.modules.push_back(std::move(module));
        }
    }
    const auto& missing = input.at("unassigned");
    result.unassigned = Taxonomy::Unassigned{missing.at("count"), missing.at("sample")};
    return result;
}

} // namespace anatomia::domains::retune::cases
