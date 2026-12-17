#include "../scene_replay.hpp"
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <iostream>

namespace {
using namespace anatomia::knowledge;
#include "scenes.inc"
#include "replay.inc"
#include "chain.inc"
#include "revision.inc"

void check(bool ok, int line) {
    if (!ok) {
        std::cerr << "scene current failed at line " << line << '\n';
        std::exit(1);
    }
}
#define CHECK(expr) check(bool(expr), __LINE__)

// Deterministically schedule a commit at any capture boundary, including
// after the last artifact. No sleeps or assumptions about thread timing.
struct Store final : SceneSource {
    std::optional<SceneAuthority> initial, closing;
    Snapshot files;
    const Snapshot* replacement = nullptr;
    int cut = -1, reads = 0, observations = 0;
    Store(const SceneAuthority& a, const Snapshot& s) : initial(a), closing(a), files(s) {}

    std::optional<SceneAuthority> observe() override {
        CHECK(observations < 2);
        return observations++ == 0 ? initial : closing;
    }
    std::optional<std::string> artifact(std::string_view path) override {
        CHECK(observations == 1);
        if (reads++ == cut && replacement) files = *replacement;
        if (path == "manifest.json") return files.ownership_manifest;
        for (const auto& f : files.files) if (f.path == path) return f.bytes;
        return std::nullopt;
    }
};

void accepted(const SceneAuthority& authority, const Snapshot& snapshot, const Reference& expected) {
    Store store(authority,snapshot);
    const auto result = read_current_scene(store);
    CHECK(result && result->generation == expected.generation);
    CHECK(store.observations == 2 && store.reads == int(expected.entries.size()+1));
    store.files = {};
    CHECK(check_scene_snapshot(expected,result->generation,result->snapshot));
}

void interrupted(const SceneAuthority& old, const SceneAuthority& next,
                 const Snapshot& first, const Snapshot& second) {
    for (int cut = 0; cut <= int(first.files.size()+1); ++cut) {
        Store store(old,first);
        store.closing = next;
        store.cut = cut;
        store.replacement = &second;
        const auto result = read_current_scene(store);
        CHECK(!result);
        if (cut == int(first.files.size()+1)) {
            CHECK(result.error() == ReadError::stale && store.observations == 2);
        }
    }
    // A writer may commit the log while the old files are all still intact.
    Store lag(old,first);
    lag.closing = next;
    CHECK(read_current_scene(lag) == std::unexpected(ReadError::stale));
}

void unavailable(const std::optional<SceneAuthority>& authority) {
    Store store({},full);
    store.initial = authority;
    CHECK(!read_current_scene(store) && store.reads == 0);
}

// Oracle-only adapter. The Node test sets cwd to its disposable write root,
// supplies fresh sync results and publishes while this reader is paused.
struct WriterTest final : SceneSource {
    static std::string read(const std::string& path) {
        std::ifstream file(path,std::ios::binary);
        CHECK(file);
        std::ostringstream bytes;
        bytes << file.rdbuf();
        CHECK(!file.bad());
        return bytes.str();
    }
    std::optional<SceneAuthority> observe() override {
        std::cout << "observe" << std::endl;
        std::string head, revision;
        CHECK(std::getline(std::cin,head) && std::getline(std::cin,revision));
        return SceneAuthority{"demo",read("data/domain-map/demo.knowledge.jsonl"),head,revision,{}};
    }
    std::optional<std::string> artifact(std::string_view path) override {
        return read("data/generated/anatomia/"+std::string(path));
    }
};
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--writer") {
        WriterTest source;
        CHECK(read_current_scene(source) == std::unexpected(ReadError::stale));
        const auto fresh = read_current_scene(source);
        CHECK(fresh && fresh->generation == restore_ref.generation);
        CHECK(check_scene_snapshot(restore_ref,fresh->generation,fresh->snapshot));
        std::cout << "rejected conflict and verified retry" << std::endl;
        return 0;
    }
    const SceneAuthority old{"demo",full_log,full_ref.generation.head,full_ref.generation.source_revision,{}};
    const SceneAuthority latest{"demo",full_log+clear_line+replace_line+restore_line,
                                restore_ref.generation.head,old.source_revision,{}};
    const SceneAuthority base{"demo",base_line,base_ref.generation.head,base_code.source_revision,{base_code}};
    const SceneAuthority edit{"demo",base_line+literal_line+edit_line,edit_ref.generation.head,
                              edit_code.source_revision,{base_code,literal_code,edit_code}};
    accepted(old,full,full_ref);
    accepted(latest,restore_snapshot,restore_ref);
    accepted(base,base_snapshot,base_ref);
    accepted(edit,edit_snapshot,edit_ref);
    interrupted(old,latest,full,restore_snapshot);
    interrupted(base,edit,base_snapshot,edit_snapshot);

    // A restored graph has the original source and fingerprint, but a new head.
    CHECK(old.source_revision == latest.source_revision && old.committed_head != latest.committed_head);
    CHECK(full_ref.generation.definition_fingerprint == restore_ref.generation.definition_fingerprint);
    Store stale(latest,full), future(old,restore_snapshot), partial(old,rehashed);
    CHECK(!read_current_scene(stale) && !read_current_scene(future) && !read_current_scene(partial));
    Store lost(old,full);
    lost.closing.reset();
    CHECK(read_current_scene(lost) == std::unexpected(ReadError::unverified));
    Store changed(edit,edit_snapshot);
    changed.closing->source_revision = base.source_revision;
    CHECK(read_current_scene(changed) == std::unexpected(ReadError::stale));
    Store damaged(old,full);
    damaged.closing->log.pop_back();
    CHECK(read_current_scene(damaged) == std::unexpected(ReadError::stale));
    Store missing(old,full);
    missing.files.files.pop_back();
    CHECK(read_current_scene(missing) == std::unexpected(ReadError::incomplete));

    // Mix every subset of artifacts that actually differs. Shared byte-identical
    // membership edges are interchangeable, not evidence of a newer generation.
    unsigned mixed = 0;
    CHECK(edit_snapshot.files.size() == 3 && base_snapshot.files.size() == 3);
    for (unsigned mask = 1; mask < 16; ++mask) {
        Store store(edit,edit_snapshot);
        if (mask & 1) store.files.ownership_manifest = base_snapshot.ownership_manifest;
        bool differs = mask & 1;
        for (unsigned i = 0; i < 3; ++i) {
            if (!(mask & (2u << i))) continue;
            store.files.files[i] = base_snapshot.files[i];
            differs |= store.files.files[i].bytes != edit_snapshot.files[i].bytes;
        }
        CHECK(read_current_scene(store).has_value() == !differs);
        mixed += differs;
    }
    CHECK(mixed == 14);
    unavailable(std::nullopt);
    auto bad = latest;
    bad.log = old.log; // valid prefix with identical source and graph
    unavailable(bad);
    bad = latest;
    bad.committed_head.clear();
    unavailable(bad);
    bad = old;
    bad.log += unsupported_log;
    unavailable(bad);
    bad = old;
    bad.project = "foreign";
    unavailable(bad);
    bad = edit;
    bad.source_revision = base.source_revision;
    unavailable(bad);
    bad = edit;
    bad.evidence.pop_back();
    unavailable(bad);
    bad = old;
    bad.log.clear();
    unavailable(bad);
    std::cout << "4 stable captures; 11 commit boundaries and 2 delayed publications rejected; "
              << mixed << " differing byte combinations rejected; 8 unverifiable inputs blocked before I/O\n";
}
