#include "derive_cases.hpp"
#include "knowledge/entrypoint/project_reader.hpp"

namespace anatomia::knowledge {
namespace {
constexpr auto kEntryInspection =
    "read an entry projection from a project and compare its revision and log to Node";
LAPILLI_TEST(kEntryInspection) {
    const auto row = cases::derive_fixture().at("entry");
    cases::Directory directory;
    const auto project = cases::demo_project(directory);
    const auto paths = entry_point_knowledge_paths(project).value();
    const auto path = lapilli::fs::from_utf8(paths.manifest_path);
    const auto log = lapilli::fs::from_utf8(paths.knowledge_log_path);
    std::filesystem::create_directories(path.parent_path());
    std::filesystem::create_directories(log.parent_path());
    LAPILLI_CHECK_EQ(compute_entry_point_source_revision(project).value(),
                     cases::field(row, "revision"));
    const auto missing = read_project_entry_point_inspection(project);
    LAPILLI_CHECK(missing && missing->stale && !missing->manifest);
    lapilli::fs::write_file(path, cases::field(row.at("artifacts").at(0), "content"));
    const auto before = read_project_entry_point_inspection(project);
    LAPILLI_CHECK(before && !before->knowledge_head && !before->stale);
    lapilli::fs::write_file(log, cases::read_bytes("transactions.jsonl"));
    const auto current = read_project_entry_point_inspection(project);
    LAPILLI_CHECK(current && current->manifest && !current->stale);
    LAPILLI_CHECK_EQ(current->knowledge_head.value(),
                     cases::field(row.at("current"), "knowledgeHead"));
    lapilli::fs::write_file(path, lapilli::json::stringify(row.at("stale").at("manifest")));
    const auto stale = read_project_entry_point_inspection(project);
    LAPILLI_CHECK(stale && stale->stale);
    LAPILLI_CHECK(stale->stale_reasons ==
                  row.at("stale").at("staleReasons").get<std::vector<std::string>>());
    lapilli::fs::write_file(path, "{");
    LAPILLI_CHECK(!read_project_entry_point_inspection(project));
    lapilli::fs::write_file(log, "not-json\n");
    LAPILLI_CHECK(!read_project_entry_point_inspection(project));
}
} // namespace
} // namespace anatomia::knowledge
