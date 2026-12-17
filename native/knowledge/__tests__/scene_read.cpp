#include "../scene_read.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <optional>

using namespace anatomia::knowledge;
namespace {
#include "scenes.inc"

unsigned cases{};
void check(const char* name, const Reference& reference, const Generation& current,
           const Snapshot& snapshot, std::optional<ReadError> expected = {}) {
    const auto result = check_scene_snapshot(reference, current, snapshot);
    if (result.has_value() == expected.has_value() || (!result && result.error() != *expected)) {
        std::cerr << "FAIL " << name << '\n';
        std::exit(1);
    }
    ++cases;
    std::cout << (result ? "accepted " : "rejected ") << name << '\n';
}
}

int main() {
    using enum ReadError;
    const auto& now = full_ref.generation;
    check("complete", full_ref, now, full);
    check("other complete generation", later_ref, later_ref.generation, later);
    check("verified empty set", empty_ref, empty_ref.generation, empty);
    check("partial legacy stale=false", full_ref, now, shortened, content_mismatch);
    check("partial rewritten by official writer", full_ref, now, rehashed, inventory_mismatch);
    check("other inventory", full_ref, now, later, inventory_mismatch);
    check("head changed after capture", full_ref, later_ref.generation, full, stale);
    check("missing evidence", {}, now, full, unverified);
    auto ref = full_ref;
    ref.replay_verified = false;
    check("failed replay", ref, now, full, unverified);
    for (auto field : {&Generation::head, &Generation::source_revision,
                       &Generation::definition_fingerprint, &Generation::project}) {
        auto current = now;
        current.*field += "x";
        check("generation mismatch", full_ref, current, full, stale);
        ref = full_ref;
        (ref.generation.*field).clear();
        check("missing generation field", ref, ref.generation, full, invalid_reference);
    }
    for (auto field : {&Generation::schema, &Generation::generator, &Generation::projection}) {
        auto current = now;
        current.*field = 2;
        check("unsupported version", full_ref, current, full, unsupported_schema);
    }
    ref = full_ref;
    ref.entries.pop_back();
    check("incomplete reference", ref, now, full, invalid_reference);
    ref = full_ref;
    ref.entries.back() = ref.entries.front();
    check("duplicate reference entry", ref, now, full, invalid_reference);
    ref = full_ref;
    ref.scene_ids.back() = ref.scene_ids.front();
    check("duplicate scene", ref, now, full, invalid_reference);
    ref = full_ref;
    ref.entries.front().content_hash.pop_back();
    check("broken expected digest", ref, now, full, invalid_reference);
    ref = full_ref;
    ref.entries.front().entity += "x";
    check("wrong entity", ref, now, full, invalid_reference);
    auto damaged = full;
    damaged.ownership_manifest.pop_back();
    check("truncated inventory", full_ref, now, damaged, inventory_mismatch);
    damaged = full;
    damaged.ownership_manifest.clear();
    check("missing inventory", full_ref, now, damaged, inventory_mismatch);
    damaged = full;
    damaged.ownership_manifest.at(damaged.ownership_manifest.find("outputFingerprint")+30) = 'X';
    check("bad output fingerprint", full_ref, now, damaged, inventory_mismatch);
    for (size_t i = 0; i < full.files.size(); ++i) {
        damaged = full;
        damaged.files.erase(damaged.files.begin()+i);
        check("missing file", full_ref, now, damaged, incomplete);
        damaged = full;
        damaged.files[i].bytes.push_back('\0');
        check("changed bytes", full_ref, now, damaged, content_mismatch);
    }
    damaged = full;
    damaged.files.front().bytes = later.files.front().bytes;
    check("cross-generation edges", full_ref, now, damaged, content_mismatch);
    damaged = full;
    damaged.files.back() = damaged.files.front();
    check("same count duplicate", full_ref, now, damaged, incomplete);
    damaged = full;
    damaged.files.push_back({"unknown", ""});
    check("unexpected extra file", full_ref, now, damaged, incomplete);
    damaged = full;
    std::ranges::reverse(damaged.files);
    check("unordered capture", full_ref, now, damaged);
    std::cout << cases << " cases passed\n";
}
