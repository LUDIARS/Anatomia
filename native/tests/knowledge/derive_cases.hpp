#pragma once
#include "cases.hpp"
#include "knowledge/canonical_json.hpp"
#include "knowledge/log_record.hpp"
#include "project/types.hpp"
#include "screens/types.hpp"

namespace anatomia::knowledge::cases {

// Read the same snapshot used to compare derived records and file contents.
inline Json derive_fixture() { return lapilli::json::parse(read_bytes("derive.json")); }

// Keep fixture strings independent of the lifetime of a temporary JSON document.
inline std::string field(const Json& row, std::string_view key) {
    return row.at(key).get<std::string>();
}

// Create a project with a write root separate from source files.
inline project::Project demo_project(const Directory& dir) {
    project::Project project_data{};
    project_data.id = "demo";
    project_data.root_path = lapilli::fs::to_utf8(dir.scratch_path());
    const auto spec = dir.scratch_path() / "spec";
    std::filesystem::create_directories(spec / "data");
    project_data.knowledge_write_root = lapilli::fs::to_utf8(spec);
    return project_data;
}

// Use the production wire format to check every record, including evidence and its ordering.
template <class Graph>
void check_records(const Graph& graph, const Json& fixture) {
    KnowledgeTransaction transaction{};
    transaction.operations.emplace_back(ReplaceDerivedSet{"owner", graph.nodes, graph.edges});
    const auto records = detail::transaction_record(transaction).at("operations").at(0);
    for (const auto key : {"nodes", "edges"}) {
        const auto text = canonical_json(records.at(key));
        LAPILLI_CHECK(text.has_value());
        LAPILLI_CHECK_EQ(text.value(), field(fixture, key));
    }
}

// Compare the complete artifact order and byte strings to the Node writer.
inline void check_artifacts(const std::vector<GeneratedArtifact>& artifacts, const Json& expected) {
    LAPILLI_CHECK_EQ(artifacts.size(), expected.size());
    for (std::size_t i = 0; i < artifacts.size(); ++i) {
        const auto& row = expected.at(i);
        LAPILLI_CHECK_EQ(artifacts.at(i).path, field(row, "path"));
        LAPILLI_CHECK_EQ(artifacts.at(i).entity_id, field(row, "entityId"));
        LAPILLI_CHECK_EQ(std::get<std::string>(artifacts.at(i).content), field(row, "content"));
    }
}

// Distinguish two screens with the same name and route, and one without a source path.
inline screens::ScreenGraph screen_fixture() {
    screens::ScreenNode node{"Overview",
                             "src/a.ts",
                             2,
                             screens::ScreenKind::Page,
                             screens::ScreenStack::Web,
                             "/same",
                             {},
                             {},
                             {},
                             "route",
                             {"ui", "core", "ui"}};
    screens::ScreenGraph graph{};
    graph.screens.push_back(node);
    node.file = "src/b.ts";
    graph.screens.push_back(node);
    node.file.clear();
    node.name = "Other";
    node.route = "/other";
    node.domains.clear();
    graph.screens.push_back(node);
    return graph;
}
} // namespace anatomia::knowledge::cases
