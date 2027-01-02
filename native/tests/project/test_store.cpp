#include "cache/transcript.hpp"
#include "common/environment.hpp"
#include "fs/test_tree.hpp"
#include "project/cache.hpp"
#include "project/file_cache.hpp"
#include "project/fingerprint.hpp"
#include "project/store.hpp"
#include "spec/stability.hpp"

#include <iostream>

namespace anatomia::project {
namespace {
namespace disk = lapilli::fs;

void exchange(const std::string& home) {
    const auto source = load_registry(home);
    LAPILLI_CHECK(source && source->selected());
    const auto project = source->get(*source->selected());
    LAPILLI_CHECK(project && project->spec_dirs);
    const auto input = disk::from_utf8(home);
    const auto output = input / "native";
    const auto registry_file = save_registry(*source, disk::to_utf8(output));
    LAPILLI_CHECK(registry_file);
    auto fingerprint = Fingerprints{}.compute_fingerprint(project->root_path, *project->spec_dirs);
    LAPILLI_CHECK(fingerprint);
    LAPILLI_CHECK_EQ(*fingerprint, disk::read_file_or_throw(input / "fingerprint", 32));
    core::AnalyzeOptions options;
    options.spec_dirs = project->spec_dirs;
    options.file_cache = std::make_shared<core::FileAnalysisCache>(disk::to_utf8(input / "files"));
    options.transcript = cache::create_jsonl_transcript(disk::to_utf8(output / "reads.jsonl"));
    const auto result = core::analyze(project->root_path, options);
    LAPILLI_CHECK(result && !result->files.empty());
    options.transcript->flush();
    const auto events = cache::read_events(disk::to_utf8(output / "reads.jsonl"));
    LAPILLI_CHECK_EQ(events.size(), result->files.size());
    for (const auto& event : events) LAPILLI_CHECK(event.at("hit") == true);
    const core::FileAnalysisCache fresh{disk::to_utf8(output / "files")};
    for (const auto& file : result->files) {
        LAPILLI_CHECK(fresh.set(file.path, file.content_hash.value(), file).has_value());
    }
    auto node = ProjectManager::load({home, {}});
    LAPILLI_CHECK(node);
    const auto on_disk = node->cache().read_snapshot(project->id);
    LAPILLI_CHECK(on_disk && on_disk->fingerprint == *fingerprint);
    auto summary = node->summary();
    LAPILLI_CHECK(summary && summary->files == result->files.size());
    LAPILLI_CHECK(
        !std::filesystem::exists(disk::from_utf8(spec::link_stability_path(project->root_path))));
    const auto existing =
        node->cached_artifact({}, "facts.json", [](const auto&) -> ProjectResult<Json> {
            return Unexpected{ProjectError{"Node artifact not found"}};
        });
    LAPILLI_CHECK(existing && existing->at("files") == result->files.size());
    auto native = ProjectManager::load({disk::to_utf8(output), {}});
    LAPILLI_CHECK(native);
    const auto full = native->get_context();
    LAPILLI_CHECK(full && (*full)->files.size() == result->files.size());
    const auto saved =
        native->cached_artifact({}, "facts.json", [](const auto& ctx) -> ProjectResult<Json> {
            return Json{{"files", ctx.files.size()}, {"functions", ctx.functions.size()}};
        });
    LAPILLI_CHECK(saved && *saved == *existing);
    std::cout << result->files.size() << " gzip entries read from Node and written by C++\n";
}

constexpr auto kManager =
    "Only completed cache misses record stability, even across snapshot refresh";
LAPILLI_TEST(kManager) {
    fs::test::TestTree tree;
    tree.write("root/cart.ts", "export function cart() { return 1; }");
    tree.write("root/spec/cart.md", "# Cart\n\nCart\n");
    const auto home = disk::to_utf8(tree.file("home"));
    ProjectManager manager{ProjectManagerOptions{home, {}}};
    ProjectInput input;
    input.name = "shop";
    input.root_path = disk::to_utf8(tree.file("root"));
    LAPILLI_CHECK(!manager.resolve_id());
    const auto project = manager.add_project(input);
    LAPILLI_CHECK(project && manager.selected() == project->id);
    LAPILLI_CHECK(manager.ensure_spec_config().value().source == SpecConfigStatus::Source::Root);
    const auto stability = tree.file("root/.anatomia/link-stability.json");
    core::AnalysisScope scope;
    scope.paths = std::vector<std::string>{"cart.ts"};
    const auto partial = manager.analyze_project({}, scope);
    LAPILLI_CHECK(partial && (*partial)->partial && !(*partial)->links->empty());
    LAPILLI_CHECK(!manager.cache().read_snapshot(project->id));
    LAPILLI_CHECK(!std::filesystem::exists(stability));
    const auto full = manager.get_context();
    LAPILLI_CHECK(full && !(*full)->partial);
    auto initial = spec::load_stability(input.root_path);
    LAPILLI_CHECK(initial && !initial->empty());
    const auto key = initial->begin()->first;
    const auto snapshot = manager.cache().read_snapshot(project->id);
    LAPILLI_CHECK(snapshot && snapshot->fingerprint == initial->begin()->second.last_fingerprint);
    LAPILLI_CHECK(initial->begin()->second.streak == 1);
    // A hit serves even a scoped request. A changed fingerprint advances the same pair.
    std::filesystem::rename(stability, tree.file("previous.json"));
    LAPILLI_CHECK(manager.analyze_project({}, scope).value() == *full);
    LAPILLI_CHECK_EQ(manager.cache().hits(), 1U);
    LAPILLI_CHECK(!std::filesystem::exists(stability));
    LAPILLI_CHECK(spec::save_stability(input.root_path, *initial));
    tree.write("root/extra.ts", "export function extra() { return 2; }");
    const auto stale = manager.summary({}, true);
    LAPILLI_CHECK(stale && stale->files == 1);
    const auto current = manager.summary();
    LAPILLI_CHECK(current && current->files == 2);
    const auto next = spec::load_stability(input.root_path);
    LAPILLI_CHECK(next && next->get(key) && next->get(key)->streak == 2);
    tree.write("root/.anatomia/link-stability.json", "malformed");
    tree.write("root/more.ts", "function more() {}");
    const auto recovered = manager.get_context();
    LAPILLI_CHECK(recovered && (*recovered)->files.size() == 3);
    LAPILLI_CHECK_EQ(disk::read_file_or_throw(stability, 128), "malformed");
    const auto updated = manager.cache().read_snapshot(project->id);
    LAPILLI_CHECK(updated && updated->counts.files == 3);
}

constexpr auto kStore =
    "Registry selection, stable identity, persisted settings and source invalidation";
LAPILLI_TEST(kStore) {
    fs::test::TestTree tree;
    const auto home = disk::to_utf8(tree.file("home"));
    LAPILLI_CHECK(load_registry(home).value().list().empty());
    ProjectRegistry registry;
    ProjectInput input;
    input.name = "Éclair Ａ";
    input.root_path = disk::to_utf8(tree.file("src"));
    input.languages = std::vector{Lang::TypeScript, Lang::CSharp};
    input.spec_dirs = std::vector{disk::to_utf8(tree.file("spec"))};
    const auto first = registry.add(input);
    LAPILLI_CHECK(first && first->id == "e-clair-a");
    LAPILLI_CHECK_EQ(registry.add(input).value().added_at, first->added_at);
    input.root_path += "2";
    auto other = registry.add(input);
    LAPILLI_CHECK(other && other->id == first->id + "-" + root_hash(input.root_path).value());
    LAPILLI_CHECK(registry.select(other->id).has_value());
    LAPILLI_CHECK(save_registry(registry, home).has_value());
    auto restored = load_registry(home);
    LAPILLI_CHECK(restored && restored->selected() == other->id);
    LAPILLI_CHECK_EQ(restored->list().size(), 2U);
    LAPILLI_CHECK(restored->remove(other->id) && restored->selected() == first->id);
    LAPILLI_CHECK_EQ(restored->get(first->id).value().languages, first->languages);
    LAPILLI_CHECK(!restored->select("missing"));
    tree.write("src/a.ts", "function a() {}");
    tree.write("spec/v.json", "{}");
    Fingerprints memo;
    auto original = memo.compute_fingerprint(first->root_path, *first->spec_dirs);
    LAPILLI_CHECK(original);
    tree.write("src/a.ts", "function a() {}");
    LAPILLI_CHECK_EQ(*original,
                     memo.compute_fingerprint(first->root_path, *first->spec_dirs).value());
    tree.write("spec/v.json", "[]\n");
    LAPILLI_CHECK(*original !=
                  memo.compute_fingerprint(first->root_path, *first->spec_dirs).value());
    if (const auto external = anatomia::read_environment_variable("ANATOMIA_PROJECT_EXCHANGE"))
        exchange(*external);
}
} // namespace
} // namespace anatomia::project
