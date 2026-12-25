#pragma once

#include "context/load_context.hpp"
#include "dag/dag_cases.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <string>

namespace anatomia::graph::cases {
// Read only the committed output of scripts/native/dump/05-graph.mjs.
inline Json oracle() {
    return lapilli::json::parse_strict(dag::cases::read("golden/05/graph.json"));
}

// Decode the three Node snapshots with the same G1 context reader as downstream users.
inline core::AnalysisContext context(const Json& data, const std::string& name,
                                     const std::string& graph = "graph") {
    if (name != "sample") {
        auto loaded = tests::context::load_context(
            lapilli::fs::from_utf8("golden/context/" + name + ".json"));
        LAPILLI_CHECK(loaded.has_value());
        return std::move(*loaded);
    }
    Json functions = Json::array();
    for (const auto& file : data.at("files"))
        for (const auto& fn : file.at("functions")) functions.push_back(fn);
    const Json input = {{"repoPath", "sample"},
                        {"files", data.at("files")},
                        {"functions", functions},
                        {"graph", data.at(graph)}};
    auto loaded = tests::context::parse_context(lapilli::json::stringify(input));
    LAPILLI_CHECK(loaded.has_value());
    return std::move(*loaded);
}

// Check both UTF-16 source positions and the original file path.
inline void same_range(const SourceRange& a, const SourceRange& b) {
    LAPILLI_CHECK_EQ(a.file_path, b.file_path);
    LAPILLI_CHECK_EQ(a.start.line, b.start.line);
    LAPILLI_CHECK_EQ(a.start.column, b.start.column);
    LAPILLI_CHECK_EQ(a.end.line, b.end.line);
    LAPILLI_CHECK_EQ(a.end.column, b.end.column);
}
// Preserve the array order written by the Node generator.
inline std::vector<AnchorId> ids(const Json& expected) {
    std::vector<AnchorId> result;
    for (const auto& id : expected) result.push_back({id.get<std::string>()});
    return result;
}
} // namespace anatomia::graph::cases
