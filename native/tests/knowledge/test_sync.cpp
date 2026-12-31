#include "derive_cases.hpp"
#include "entrypoints/types.hpp"
#include "knowledge/entrypoint/sync.hpp"
#include "knowledge/scene/sync.hpp"

namespace anatomia::knowledge {
namespace {
template <class Request, class Sync>
void check_sync(Request& request, Sync sync, const Json& row) {
    cases::Directory dir;
    const auto log = dir.scratch_path() / "knowledge.jsonl";
    request.knowledge_log_path = lapilli::fs::to_utf8(log);
    request.generated_root = lapilli::fs::to_utf8(dir.scratch_path() / "generated");
    request.read_current_source_revision = []() -> KnowledgeResult<std::string> {
        return std::string{"rev"};
    };
    const auto first = sync(request);
    LAPILLI_CHECK(first.has_value());
    LAPILLI_CHECK(first->canonical_changed && first->transaction && first->projection);
    LAPILLI_CHECK(!first->projections_stale);
    LAPILLI_CHECK_EQ(first->knowledge_head, cases::field(row, "head"));
    LAPILLI_CHECK_EQ(cases::read_bytes(log), cases::field(row, "bytes"));
    const auto conflict = sync(request);
    LAPILLI_CHECK(!conflict);
    LAPILLI_CHECK_EQ(conflict.error().message, cases::field(row, "conflict"));
    request.expected_head = first->knowledge_head;
    const auto again = sync(request);
    LAPILLI_CHECK(again && !again->canonical_changed && !again->transaction && again->projection);
    request.read_current_source_revision = []() -> KnowledgeResult<std::string> {
        return std::string{"old"};
    };
    const auto stale = sync(request);
    LAPILLI_CHECK(!stale);
    LAPILLI_CHECK_EQ(stale.error().message, cases::field(row, "stale"));
    LAPILLI_CHECK_EQ(cases::read_bytes(log), cases::field(row, "bytes"));
}

constexpr auto kSyncGraphs =
    "commit and refresh both derived sets with Node-compatible transactions";
LAPILLI_TEST(kSyncGraphs) {
    const auto rows = cases::derive_fixture().at("sync");
    EntryPointSyncRequest entry;
    entry.canonical = {"demo", "rev", "def", std::make_shared<entrypoints::EntryPointGraph>(),
                       {},     {}};
    check_sync(entry, sync_canonical_entry_points, rows.at("entry"));
    SceneSyncRequest scene;
    scene.graph = {"demo", "rev", "def", {}, {}, {}};
    check_sync(scene, sync_canonical_scenes, rows.at("scene"));
}

constexpr auto kPostCommit = "preserve committed log after a source change during publication";
LAPILLI_TEST(kPostCommit) {
    cases::Directory dir;
    SceneSyncRequest scene;
    scene.graph = {"demo", "rev", "def", {}, {}, {}};
    const auto log = dir.scratch_path() / "log";
    scene.knowledge_log_path = lapilli::fs::to_utf8(log);
    scene.generated_root = lapilli::fs::to_utf8(dir.scratch_path() / "generated");
    scene.read_current_source_revision = [&log]() -> KnowledgeResult<std::string> {
        return std::string{std::filesystem::exists(log) ? "changed" : "rev"};
    };
    const auto result = sync_canonical_scenes(scene);
    LAPILLI_CHECK(result && result->canonical_changed && result->projections_stale);
    LAPILLI_CHECK(!result->projection && result->projection_error.has_value());
    LAPILLI_CHECK_EQ(cases::read_bytes(log),
                     cases::field(cases::derive_fixture().at("sync").at("scene"), "bytes"));
}
} // namespace
} // namespace anatomia::knowledge
