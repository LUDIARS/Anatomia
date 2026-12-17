#include "../scene_replay.hpp"
#ifdef TEST_TS_REVISIONS
#include "../../dag/typescript.hpp"
#endif
#include <cstdlib>
#include <iostream>

namespace {
using namespace anatomia::knowledge;
#include "scenes.inc"
#include "replay.inc"
#include "chain.inc"
#include "revision.inc"

void check(bool ok, int line) {
    if (!ok) {
        std::cerr << "scene replay failed at line " << line << '\n';
        std::exit(1);
    }
}
#define CHECK(expr) check(bool(expr), __LINE__)

void compare(const std::string& log, const Reference& golden, const Snapshot& snapshot,
             std::span<const CodeEvidence> evidence = {}) {
    for (int pass = 0; pass < 2; ++pass) {
        const auto ref = replay_scene_log(log, golden.generation,evidence);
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

CodeEvidence analyzed(const std::string& source, const CodeEvidence& golden) {
#ifdef TEST_TS_REVISIONS
    const auto file = anatomia::dag::typescript_definitions(source,"ui/page.ts");
    CHECK(file && file->size() == 1);
    const auto& f = file->front().anchor;
    CHECK(f.normalized.name == golden.name && f.anchors.id == golden.anchor);
    return {golden.source_revision,f.normalized.name,f.anchors.id};
#else
    (void)source;
    return golden;
#endif
}

void revisions() {
    std::vector<CodeEvidence> evidence{analyzed(base_source,base_code)};
    compare(base_line,base_ref,base_snapshot,evidence);
    evidence.push_back(analyzed(literal_source,literal_code));
    const auto interim = base_line + literal_line;
    compare(interim,literal_ref,literal_snapshot,evidence);
    const auto log = interim + edit_line;
    const auto& g = edit_ref.generation;
    CHECK(!replay_scene_log(log,g,evidence));
    evidence.push_back(analyzed(edit_source,edit_code));
    compare(log,edit_ref,edit_snapshot,evidence);
    CHECK(base_code.anchor == literal_code.anchor && literal_code.anchor != edit_code.anchor);
    CHECK(base_code.source_revision != literal_code.source_revision &&
          literal_code.source_revision != edit_code.source_revision);
    // Exact same two membership edges across all three revisions.
    CHECK(base_ref.entries.front().path == "scene-edges.jsonl");
    CHECK(base_ref.entries.front().content_hash == literal_ref.entries.front().content_hash);
    CHECK(base_ref.entries.front().content_hash == edit_ref.entries.front().content_hash);
    const auto current = replay_scene_log(log,g,evidence);
    CHECK(current && !check_scene_snapshot(*current,g,base_snapshot));
    CHECK(!check_scene_snapshot(*current,g,literal_snapshot));
    CHECK(!check_scene_snapshot(base_ref,g,base_snapshot));
    auto mixed = g;
    mixed.source_revision = literal_code.source_revision;
    CHECK(!replay_scene_log(log,mixed,evidence));
    CHECK(!replay_scene_log(log,g));
    CHECK(!replay_scene_log(interim,literal_ref.generation,evidence));
    CHECK(!replay_scene_log(base_line+edit_line,g,evidence));
    auto wrong = evidence;
    wrong.back().anchor = base_code.anchor;
    CHECK(!replay_scene_log(log,g,wrong));
    wrong = evidence;
    wrong.front().source_revision = g.source_revision;
    CHECK(!replay_scene_log(log,g,wrong));
    wrong = evidence;
    wrong[1].name = "other";
    CHECK(!replay_scene_log(log,g,wrong));
    std::cout << "3 source revisions x2 matched; stable membership; anchors "
              << base_code.anchor << " -> " << literal_code.anchor << " -> " << edit_code.anchor << '\n';
}

void chain() {
    const auto cleared = full_log + clear_line;
    const auto replaced = cleared + replace_line;
    const auto restored = replaced + restore_line;
    compare(cleared,clear_ref,clear_snapshot);
    compare(replaced,replace_ref,replace_snapshot);
    compare(restored,restore_ref,restore_snapshot);
    const auto g = restore_ref.generation;
    const auto current = replay_scene_log(restored,g);
    CHECK(current && current->scene_ids == full_ref.scene_ids);
    CHECK(g.definition_fingerprint == full_ref.generation.definition_fingerprint);
    CHECK(g.head != full_ref.generation.head);
    CHECK(!check_scene_snapshot(*current,g,full));
    CHECK(!check_scene_snapshot(*current,g,replace_snapshot));
    CHECK(!replay_scene_log(restored,full_ref.generation));
    CHECK(!replay_scene_log(full_log,g));
    CHECK(!replay_scene_log(replaced,g));
    CHECK(!replay_scene_log(clear_line+replace_line+restore_line,g));
    CHECK(!replay_scene_log(full_log+replace_line+restore_line,g));
    CHECK(!replay_scene_log(cleared+restore_line,g));
    CHECK(!replay_scene_log(full_log+replace_line+clear_line+restore_line,g));
    CHECK(!replay_scene_log(cleared+clear_line+replace_line+restore_line,g));
    CHECK(!replay_scene_log(restored+restore_line,g));
    CHECK(!replay_scene_log(cleared+unsupported_log+replace_line+restore_line,g));
    CHECK(!replay_scene_log(full_log+"\n"+clear_line+replace_line+restore_line,g));
    CHECK(!replay_scene_log(restored.substr(0,restored.size()-1),g));
    CHECK(!replay_scene_log(cleared+replace_line.substr(0,200)+restore_line,g));
    auto duplicate = clear_ref.generation;
    duplicate.head = duplicate_head;
    CHECK(!replay_scene_log(full_log+duplicate_line,duplicate));
    auto mixed = replace_ref.generation;
    mixed.definition_fingerprint = g.definition_fingerprint;
    CHECK(!replay_scene_log(replaced,mixed));
    auto corrupt = clear_line;
    corrupt.replace(corrupt.find(clear_ref.generation.head),g.head.size(),g.head);
    CHECK(replay_scene_log(full_log+corrupt+replace_line+restore_line,g) ==
          std::unexpected(ReplayError::invalid_digest));
    std::size_t rejected = 0;
    for (std::size_t n = full_log.size(); n < restored.size(); ++n) {
        CHECK(!replay_scene_log(std::string_view(restored).substr(0,n),g));
        ++rejected;
    }
    std::cout << "Node chain 2/3/4 x2 matched; " << rejected
              << " additional prefixes rejected; replacement, order, gap and duplicate checks passed\n";
}

}

int main() {
    revisions();
    chain();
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
