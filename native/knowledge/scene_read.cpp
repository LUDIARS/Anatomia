#include "scene_read.hpp"
#include "../dag/hash.hpp"
#include <map>
#include <string_view>

namespace anatomia::knowledge {
namespace {
using std::string_view;

bool digest(string_view value) {
    return value.size() == 71 && value.starts_with("sha256:") &&
           value.find_first_not_of("0123456789abcdef", 7) == string_view::npos;
}

// Restrict to the existing scene writer's ASCII identifiers. This also
// makes all JSON strings emitted below free of escapes and control bytes.
bool segment(string_view value) {
    constexpr string_view alnum = "abcdefghijklmnopqrstuvwxyz0123456789";
    return !value.empty() && alnum.contains(value.front()) &&
           value.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._~-") == string_view::npos;
}

std::expected<std::string, ReadError> ownership_bytes(const Reference& ref) {
    const auto& g = ref.generation;
    if (!segment(g.project) || !digest(g.head) || !digest(g.source_revision) ||
        !digest(g.definition_fingerprint)) return std::unexpected(ReadError::invalid_reference);

    // buildSceneProjection always writes both files, even with no scenes.
    std::map<std::string, std::string> required{
        {"scene-manifest.json", "scene-manifest:" + g.project},
        {"scene-edges.jsonl", "scene-edges:" + g.project}};
    const auto prefix = "scene:" + g.project + "/";
    for (const auto& id : ref.scene_ids) {
        if (!id.starts_with(prefix)) return std::unexpected(ReadError::invalid_reference);
        const auto name = id.substr(prefix.size());
        if (!segment(name)) return std::unexpected(ReadError::invalid_reference);
        const auto hash = dag::sha256_hex(id);
        if (!hash) return std::unexpected(ReadError::digest_failed);
        auto path = "scenes/" + name + "-" + hash->substr(0, 10) + ".md";
        if (!required.emplace(path, id).second) return std::unexpected(ReadError::invalid_reference);
    }

    // Match canonicalJson(entries) in artifact-writer.ts. Keep the original
    // localeCompare ordering supplied by the adapter, never re-sort in C++.
    std::string entries = "[";
    for (const auto& e : ref.entries) {
        const auto found = required.find(e.path);
        if (found == required.end() || found->second != e.entity || !digest(e.content_hash))
            return std::unexpected(ReadError::invalid_reference);
        required.erase(found);
        if (entries.size() > 1) entries += ',';
        entries += "{\"contentHash\":\"" + e.content_hash + "\",\"entityId\":\"" +
                   e.entity + "\",\"path\":\"" + e.path + "\"}";
    }
    if (!required.empty()) return std::unexpected(ReadError::invalid_reference);
    entries += ']';
    const auto output = dag::sha256_hex(entries);
    if (!output) return std::unexpected(ReadError::digest_failed);
    return "{\"files\":" + entries + ",\"generatorSchema\":1,\"knowledgeHead\":\"" + g.head +
           "\",\"outputFingerprint\":\"sha256:" + *output +
           "\",\"projectionSchema\":1,\"schemaVersion\":1,\"sourceFingerprint\":\"" +
           g.definition_fingerprint + "\",\"sourceRevision\":\"" + g.source_revision + "\"}\n";
}
}

std::expected<bool,ReadError> matches_inventory(const Reference& ref,const std::string& bytes) {
    const auto expected=ownership_bytes(ref);
    if (!expected) return std::unexpected(expected.error());
    return bytes==*expected;
}

static std::expected<void, ReadError> check_inventory(
    const Reference& ref, const Generation& current, const Snapshot& snapshot, bool missing) {
    if (!ref.replay_verified) return std::unexpected(ReadError::unverified);
    if (current.schema != 1 || current.generator != 1 || current.projection != 1)
        return std::unexpected(ReadError::unsupported_schema);
    if (ref.generation != current) return std::unexpected(ReadError::stale);
    const auto expected = matches_inventory(ref,snapshot.ownership_manifest);
    if (!expected) return std::unexpected(expected.error());
    if (!*expected) return std::unexpected(ReadError::inventory_mismatch);

    std::map<string_view, string_view> remaining;
    for (const auto& e : ref.entries) remaining.emplace(e.path, e.content_hash);
    if (missing && remaining.erase("scene-manifest.json")!=1)
        return std::unexpected(ReadError::invalid_reference);
    for (const auto& file : snapshot.files) {
        const auto found = remaining.find(file.path);
        if (found == remaining.end()) return std::unexpected(ReadError::incomplete);
        const auto hash = dag::sha256_hex(file.bytes);
        if (!hash) return std::unexpected(ReadError::digest_failed);
        if (*hash != found->second.substr(7)) return std::unexpected(ReadError::content_mismatch);
        remaining.erase(found);
    }
    if (!remaining.empty()) return std::unexpected(ReadError::incomplete);
    return {};
}

std::expected<void, ReadError> check_scene_snapshot(
    const Reference& ref,const Generation& current,const Snapshot& snapshot) {
    return check_inventory(ref,current,snapshot,false);
}

bool only_scene_manifest_absent(const Reference& ref,const Generation& current,const Snapshot& snapshot) {
    return check_inventory(ref,current,snapshot,true).has_value();
}
}
