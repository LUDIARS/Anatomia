#include "cache/transcript.hpp"
#include "fs/test_tree.hpp"
#include "project/file_cache.hpp"
#include "project/fingerprint.hpp"
#include "project/store.hpp"

#include <cstdlib>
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
    std::cout << result->files.size() << " gzip entries read from Node and written by C++\n";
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
    if (const auto* external = std::getenv("ANATOMIA_PROJECT_EXCHANGE")) exchange(external);
}
} // namespace
} // namespace anatomia::project
