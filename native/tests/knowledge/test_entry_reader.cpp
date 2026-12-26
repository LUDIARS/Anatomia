#include "derive_cases.hpp"
#include "knowledge/entrypoint/derive.hpp"
#include "knowledge/entrypoint/projection.hpp"
#include "knowledge/inspection.hpp"

namespace anatomia::knowledge {
namespace {
using Strings = std::vector<std::string>;

void check_entry_state(const EntryPointInspection& state, const Json& row) {
    LAPILLI_CHECK_EQ(state.stale, row.at("stale").get<bool>());
    LAPILLI_CHECK(state.stale_reasons == row.at("staleReasons").get<Strings>());
    LAPILLI_CHECK_EQ(state.source_revision, cases::field(row, "sourceRevision"));
    LAPILLI_CHECK_EQ(state.manifest.has_value(), !row.at("manifest").is_null());
    LAPILLI_CHECK_EQ(state.knowledge_head.has_value(), !row.at("knowledgeHead").is_null());
    if (state.knowledge_head)
        LAPILLI_CHECK_EQ(*state.knowledge_head, cases::field(row, "knowledgeHead"));
}

void check_entry_materialization(const EntryPointGraphManifest& manifest,
                                 const project::Project& project_data, const Json& row) {
    FunctionNode fn{};
    fn.id = AnchorId{"anchor"};
    fn.name = "start";
    fn.signature = "start()";
    fn.signature_shape = fn.signature;
    fn.source_range = {
        {2, 0}, {5, 0}, detail::artifact_path(project_data.root_path, "src/start.ts")};
    lapilli::OrderedSet<std::string> known;
    known.add("known");
    const MaterializeEntryPointInput input{manifest.graph, project_data.root_path, {fn}, known};
    const auto graph = materialize_entry_point_graph(input);
    LAPILLI_CHECK(graph.has_value());
    cases::check_records(graph.value(), row);
    const auto projection = build_entry_point_projection(graph.value(), manifest.knowledge_head);
    LAPILLI_CHECK(projection.has_value());
    cases::check_artifacts(projection.value().artifacts, row.at("artifacts"));
    LAPILLI_CHECK(!materialize_entry_point_graph({}));
}

constexpr auto kEntryProjection =
    "entry manifest, log head, derived records and projection agree with Node";
LAPILLI_TEST(kEntryProjection) {
    const auto data = cases::derive_fixture();
    const auto& row = data.at("entry");
    cases::Directory dir;
    const auto project_data = cases::demo_project(dir);
    const auto paths = entry_point_knowledge_paths(project_data).value();
    const auto stamp = detail::projection_source_stamp(project_data.root_path, paths.write_root);
    LAPILLI_CHECK_EQ(stamp, cases::field(data, "fingerprint"));
    const auto revision = detail::source_revision_from(stamp, cases::field(data, "config"));
    LAPILLI_CHECK_EQ(revision, cases::field(row, "revision"));
    const auto missing = detail::inspect_entry_projection(paths, {}, revision).value();
    check_entry_state(missing, row.at("missing"));
    const auto path = lapilli::fs::from_utf8(paths.manifest_path);
    lapilli::fs::write_file(path, cases::field(row.at("artifacts").at(0), "content"));
    const auto empty = detail::inspect_head(paths.knowledge_log_path).value();
    check_entry_state(detail::inspect_entry_projection(paths, empty, revision).value(),
                      row.at("before"));
    lapilli::fs::write_file(lapilli::fs::from_utf8(paths.knowledge_log_path),
                            cases::read_bytes("transactions.jsonl"));
    const auto head = detail::inspect_head(paths.knowledge_log_path).value();
    const auto current = detail::inspect_entry_projection(paths, head, revision).value();
    check_entry_state(current, row.at("current"));
    check_entry_materialization(current.manifest.value(), project_data, row);
    lapilli::fs::write_file(path, lapilli::json::stringify(row.at("stale").at("manifest")));
    check_entry_state(detail::inspect_entry_projection(paths, head, revision).value(),
                      row.at("stale"));
}

constexpr auto kEntryInvalid = "reject missing or invalid entry graph fields and invalid JSON";
LAPILLI_TEST(kEntryInvalid) {
    cases::Directory dir;
    auto project_data = cases::demo_project(dir);
    const auto paths = entry_point_knowledge_paths(project_data).value();
    const auto row = cases::derive_fixture().at("entry");
    auto graph = row.at("current").at("manifest");
    graph["graphNodes"] = nullptr;
    const std::vector<Json> invalid = {nullptr, Json::array(), Json::object(), graph};
    const auto path = lapilli::fs::from_utf8(paths.manifest_path);
    for (std::size_t i = 0; i < invalid.size(); ++i) {
        lapilli::fs::write_file(path, lapilli::json::stringify(invalid.at(i)));
        const auto read = detail::inspect_entry_projection(paths, {}, "");
        LAPILLI_CHECK(!read);
        LAPILLI_CHECK_EQ(read.error().message, row.at("errors").at(i).get<std::string>());
    }
    lapilli::fs::write_file(path, "{");
    LAPILLI_CHECK(!detail::inspect_entry_projection(paths, {}, ""));
    project_data.id = "UPPER";
    LAPILLI_CHECK(!entry_point_knowledge_paths(project_data));
    LAPILLI_CHECK(!scene_knowledge_paths(project_data));
}
} // namespace
} // namespace anatomia::knowledge
