#pragma once

#include <expected>
#include <string>
#include <vector>

namespace anatomia::knowledge {
struct Generation {
    std::string project, head, source_revision, definition_fingerprint;
    unsigned schema{}, generator{}, projection{};
    bool operator==(const Generation&) const = default;
};

struct Entry {
    std::string path, entity, content_hash;
};

// Trusted adapter input only. Rebuild entries in writer order from verified
// replay and current source, independently of the files being considered.
// No evidence (including a failed replay) must never authorize a read.
struct Reference {
    Generation generation;
    bool replay_verified{};
    std::vector<std::string> scene_ids;
    std::vector<Entry> entries;
};

struct Artifact {
    std::string path, bytes;
};

struct Snapshot {
    std::string ownership_manifest;
    std::vector<Artifact> files;
};

enum class ReadError {
    unverified, unsupported_schema, stale, invalid_reference,
    inventory_mismatch, incomplete, content_mismatch, digest_failed
};

// Check one immutable capture against the independently rebuilt reference.
// Supply the generation rechecked after capture. Consume these exact bytes
// only on success; reopening paths would lose the integrity guarantee.
[[nodiscard]] std::expected<void, ReadError> check_scene_snapshot(
    const Reference&, const Generation& current, const Snapshot&);
// Inventory selection only. The selected snapshot still needs full validation.
[[nodiscard]] std::expected<bool,ReadError> matches_inventory(const Reference&,const std::string&);
// Diagnostic only. Never permits a scene read.
[[nodiscard]] bool only_scene_manifest_absent(const Reference&,const Generation&,const Snapshot&);
}
