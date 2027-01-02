#include "derive_cases.hpp"
#include "knowledge/inspection.hpp"
#include "knowledge/manifest.hpp"
#include "knowledge/scene/reader.hpp"

namespace anatomia::knowledge {
namespace {
using Strings = std::vector<std::string>;
void write_manifest(const std::string& path, const Json& row) {
    lapilli::fs::write_file(lapilli::fs::from_utf8(path),
                            cases::field(row.at("artifacts").at(0), "content"));
}

void install_notes(const std::filesystem::path& root, const Json& row) {
    lapilli::fs::write_file(root / "b.md", row.at("files").at(1).get<std::string>());
    lapilli::fs::write_file(root / "a.md", row.at("files").at(0).get<std::string>());
    lapilli::fs::write_file(root / "skipped.MD", "not an annotation");
}

constexpr auto kProjectScene =
    "read saved scenes against the project log, approved links and annotation files";
LAPILLI_TEST(kProjectScene) {
    const auto row = cases::derive_fixture().at("scene");
    cases::Directory dir;
    const auto project = cases::demo_project(dir);
    const auto paths = scene_knowledge_paths(project).value();
    const auto missing = read_project_scene_inspection(project);
    LAPILLI_CHECK(!missing && missing.error().code == KnowledgeError::Missing);
    const auto revision = compute_scene_source_revision(project).value();
    LAPILLI_CHECK_EQ(revision, cases::field(row, "sourceRevision"));
    write_manifest(paths.manifest_path, row);
    const auto empty = read_project_scene_inspection(project).value();
    LAPILLI_CHECK(empty.stale && empty.stale_reasons == Strings{"knowledge-head-mismatch"});
    const auto log = lapilli::fs::from_utf8(paths.knowledge_log_path);
    lapilli::fs::write_file(log, cases::read_bytes("transactions.jsonl"));
    install_notes(dir.scratch_path() / "spec/data/scene-annotations", row);
    const auto current = read_project_scene_inspection(project).value();
    LAPILLI_CHECK_EQ(Json(current.stale_reasons), Json::array());
    LAPILLI_CHECK(!current.stale);
    const auto expected = row.at("current").at("manifest");
    const auto rendered = canonical_json(detail::scene_manifest_json(current.manifest)).value();
    const auto reference = canonical_json(expected).value();
    LAPILLI_CHECK_EQ(rendered, reference);
    LAPILLI_CHECK_EQ(current.scenes.size(), 2U);
    const auto& first = current.scenes.at(0).annotation.value();
    LAPILLI_CHECK_EQ(first.label.value(), "新");
    LAPILLI_CHECK(!current.scenes.at(1).annotation);
    lapilli::fs::write_file(dir.scratch_path() / "spec/data/spec-links.json", "{}\n");
    const auto updated = compute_scene_source_revision(project).value();
    LAPILLI_CHECK_EQ(updated, cases::field(row, "withLinks"));
    LAPILLI_CHECK(read_project_scene_inspection(project).value().stale_reasons ==
                  Strings{"source-revision-mismatch"});
    lapilli::fs::write_file(log, "{\n");
    LAPILLI_CHECK(!read_project_scene_inspection(project));
}

constexpr auto kSceneFreshness =
    "distinguish omitted, null and string head and filter observations by saved scene identity";
LAPILLI_TEST(kSceneFreshness) {
    cases::Directory dir;
    const auto row = cases::derive_fixture().at("scene");
    const auto path = scene_knowledge_paths(cases::demo_project(dir)).value().manifest_path;
    write_manifest(path, row);
    const auto view = read_scene_manifest(path).value();
    LAPILLI_CHECK(!view.stale);
    SceneManifestExpectation expectation{"other", nullptr, "old", "old"};
    const auto stale = read_scene_manifest(path, expectation).value();
    LAPILLI_CHECK(stale.stale && stale.stale_reasons == row.at("staleReasons").get<Strings>());
    expectation = {};
    expectation.knowledge_head = std::string{};
    LAPILLI_CHECK(read_scene_manifest(path, expectation).value().stale);
    expectation.knowledge_head = view.manifest.knowledge_head;
    std::vector<SceneObservation> observations(3);
    observations.at(1).scene_id = "unknown";
    observations.at(2).scene_id = view.scenes.at(0).id;
    const auto match = read_scene_manifest(path, expectation, {}, observations).value();
    LAPILLI_CHECK(!match.stale && match.observations.size() == 1);
    LAPILLI_CHECK(match.observations.at(0).scene_id == observations.at(2).scene_id);
    std::vector<SceneAnnotation> invalid(1);
    LAPILLI_CHECK(!read_scene_manifest(path, expectation, invalid));
}

constexpr auto kAnnotation =
    "read editable OKF fields in filename order and refuse authoritative changes";
LAPILLI_TEST(kAnnotation) {
    cases::Directory dir;
    const auto row = cases::derive_fixture().at("scene");
    const auto root = dir.scratch_path() / "scene-annotations";
    const auto path = lapilli::fs::to_utf8(root);
    LAPILLI_CHECK(read_scene_annotations(path).value().empty());
    install_notes(root, row);
    const auto notes = read_scene_annotations(path).value();
    LAPILLI_CHECK_EQ(notes.size(), 2U);
    for (std::size_t i = 0; i < notes.size(); ++i) {
        const auto& expected = row.at("annotations").at(i);
        LAPILLI_CHECK_EQ(notes.at(i).scene_id, cases::field(expected, "sceneId"));
        LAPILLI_CHECK_EQ(notes.at(i).label.value(), cases::field(expected, "label"));
        LAPILLI_CHECK_EQ(notes.at(i).description.value(), cases::field(expected, "description"));
        LAPILLI_CHECK_EQ(notes.at(i).review_note.value(), cases::field(expected, "reviewNote"));
    }
    auto bad = row.at("files").at(0).get<std::string>();
    bad.insert(bad.find("  label:"), "  origin: \"route\"\n");
    lapilli::fs::write_file(root / "bad.md", bad);
    const auto rejected = read_scene_annotations(path);
    LAPILLI_CHECK(!rejected);
    LAPILLI_CHECK_EQ(rejected.error().message, cases::field(row, "override"));
    const std::vector<Json> invalid = {
        {{"sceneId", " "}}, {{"sceneId", "ok"}, {"kind", "page"}}, {{"sceneId", 2}}};
    for (std::size_t i = 0; i < invalid.size(); ++i) {
        const auto result = validate_scene_annotation(invalid.at(i));
        LAPILLI_CHECK(!result);
        LAPILLI_CHECK_EQ(result.error().message, row.at("invalid").at(i).get<std::string>());
    }
}

constexpr auto kSceneInvalid = "diagnose invalid scene metadata, arrays, coordinates and JSON";
LAPILLI_TEST(kSceneInvalid) {
    cases::Directory dir;
    const auto row = cases::derive_fixture().at("scene");
    const auto path = scene_knowledge_paths(cases::demo_project(dir)).value().manifest_path;
    const auto file = lapilli::fs::from_utf8(path);
    auto data = row.at("current").at("manifest");
    auto missing = data;
    missing["scenes"] = nullptr;
    const std::vector<Json> invalid = {
        nullptr, Json::object(), {{"schemaVersion", 1}, {"projectionSchema", 1}}, missing};
    for (std::size_t i = 0; i < invalid.size(); ++i) {
        lapilli::fs::write_file(file, lapilli::json::stringify(invalid.at(i)));
        const auto read = read_scene_manifest(path);
        LAPILLI_CHECK(!read);
        LAPILLI_CHECK_EQ(read.error().message, row.at("errors").at(i).get<std::string>());
    }
    for (const auto value : {-1.0, 1.5}) {
        data.at("scenes").at(0).at("sourceAnchor")["startLine"] = value;
        lapilli::fs::write_file(file, lapilli::json::stringify(data));
        LAPILLI_CHECK(!read_scene_manifest(path));
    }
    lapilli::fs::write_file(file, "{");
    LAPILLI_CHECK(!read_scene_manifest(path));
}
} // namespace
} // namespace anatomia::knowledge
