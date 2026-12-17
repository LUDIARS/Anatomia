#include "../scene_replay.hpp"
#include <cstdlib>
#include <iostream>

namespace {
using namespace anatomia::knowledge;
#include "scenes.inc"
#include "replay.inc"

void check(bool ok, int line) {
    if (!ok) {
        std::cerr << "scene replay failed at line " << line << '\n';
        std::exit(1);
    }
}
#define CHECK(expr) check(bool(expr), __LINE__)

void compare(const std::string& log, const Reference& golden, const Snapshot& snapshot) {
    for (int pass = 0; pass < 2; ++pass) {
        const auto ref = replay_scene_log(log, golden.generation);
        CHECK(ref && ref->replay_verified && ref->generation == golden.generation);
        CHECK(ref->scene_ids == golden.scene_ids && ref->entries.size() == golden.entries.size());
        for (std::size_t i = 0; i < golden.entries.size(); ++i) {
            const auto& a = ref->entries[i];
            const auto& b = golden.entries[i];
            CHECK(a.path == b.path && a.entity == b.entity && a.content_hash == b.content_hash);
        }
        CHECK(check_scene_snapshot(*ref, golden.generation, snapshot));
    }
}
}

int main() {
    compare(full_log,full_ref,full);
    compare(later_log,later_ref,later);
    compare(empty_log,empty_ref,empty);
    const auto g = full_ref.generation;
    const auto ref = replay_scene_log(full_log,g);
    CHECK(ref);
    CHECK(!check_scene_snapshot(*ref,g,shortened));
    CHECK(!check_scene_snapshot(*ref,g,rehashed));
    CHECK(!check_scene_snapshot(*ref,g,later));
    CHECK(!check_scene_snapshot(*ref,later_ref.generation,full));
    for (std::size_t n = 0; n < full_log.size(); ++n)
        CHECK(!replay_scene_log(std::string_view(full_log).substr(0,n),g));
    CHECK(!replay_scene_log(full_log+"\n",g));
    CHECK(!replay_scene_log(full_log+empty_log,g));
    CHECK(!replay_scene_log(full_log,later_ref.generation));
    CHECK(!replay_scene_log(later_log,g));
    CHECK(!replay_scene_log(empty_log,g));
    auto bad = g;
    bad.head = end_head;
    CHECK(!replay_scene_log(full_log,bad));
    CHECK(!replay_scene_log(full_log+end_line,bad));
    CHECK(!replay_scene_log(full_log+middle_line+end_line,bad));
    bad.head = unsupported_head;
    CHECK(!replay_scene_log(unsupported_log,bad));
    bad.head = changed_head;
    CHECK(!replay_scene_log(changed_log,bad));
    bad.head = later_ref.generation.head;
    auto forged = full_log;
    forged.replace(forged.find(g.head),g.head.size(),bad.head);
    CHECK(replay_scene_log(forged,bad) == std::unexpected(ReplayError::invalid_digest));
    bad = g;
    bad.definition_fingerprint = later_ref.generation.definition_fingerprint;
    CHECK(!replay_scene_log(full_log,bad));
    bad = g;
    bad.source_revision = g.head;
    CHECK(!replay_scene_log(full_log,bad));
    bad = g;
    bad.project = "other";
    CHECK(!replay_scene_log(full_log,bad));
    for (auto field : {&Generation::schema,&Generation::generator,&Generation::projection}) {
        bad = g;
        ++(bad.*field);
        CHECK(!replay_scene_log(full_log,bad));
    }
    for (const auto key : {"replace-derived-set","scene-transitions-to","derivedOwner",
                           "transitionSceneIds","route-id","previousHead","schemaVersion"}) {
        auto broken = full_log;
        broken.erase(broken.find(key),1);
        CHECK(!replay_scene_log(broken,g));
    }
    std::cout << "3 Node inventories x2 matched; " << full_log.size()
              << " proper prefixes rejected; generation, graph, chain and snapshot checks passed\n";
}
