#include "generation.hpp"

#include "canonical_json.hpp"
#include "persistence.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <bit>
#include <filesystem>
#include <map>
#include <set>
#include <system_error>
#include <utility>

namespace anatomia::knowledge::detail {
namespace {
namespace fs = std::filesystem;
using lapilli::fs::from_utf8;
using lapilli::fs::to_utf8;

struct Artifact {
    std::string path;
    std::string bytes;
    std::string entity_id;
};

struct BeforeImage {
    fs::path path;
    std::optional<std::string> bytes;
};

// Only text normalizes CR and CRLF. Binary artifacts are byte-preserving.
std::string artifact_bytes(const GeneratedArtifact& input) {
    std::string bytes;
    if (const auto* text = std::get_if<std::string>(&input.content)) {
        bool after_cr = false;
        for (const auto c : *text) {
            if (c != '\n' || !after_cr) bytes += c == '\r' ? '\n' : c;
            after_cr = c == '\r';
        }
    } else {
        for (const auto byte : std::get<std::vector<std::byte>>(input.content)) {
            bytes += std::bit_cast<char>(byte);
        }
    }
    return bytes;
}

bool reserved_path(const std::string& path) {
    return path == "manifest.json" || path == ".anatomia.lock" ||
           (path.starts_with(".manifest-") && path.ends_with(".tmp") &&
            path.find_first_of("\n\r") == std::string::npos && !path.contains("\u2028") &&
            !path.contains("\u2029"));
}

KnowledgeResult<std::string> safe_path(const std::string& raw) {
    std::string path = raw;
    std::ranges::replace(path, '\\', '/');
    if (path.starts_with("./")) path.erase(0, 2);
    const auto parts = lapilli::text::split(path, '/');
    const auto local = from_utf8(path);
    if (path.empty() || reserved_path(path) || local.has_root_path() || path.contains('\0') ||
        std::ranges::any_of(parts, [](const auto& part) { return part.empty() || part == ".."; })) {
        return knowledge_failure(KnowledgeError::InvalidInput,
                                 "generated artifact path is unsafe: " + raw);
    }
    const auto child = lapilli::fs::to_posix(local.lexically_normal());
    if (reserved_path(child))
        return knowledge_failure(KnowledgeError::InvalidInput,
                                 "generated artifact path is unsafe: " + path);
    if (child.starts_with(".."))
        return knowledge_failure(KnowledgeError::InvalidInput,
                                 "generated artifact escapes root: " + path);
    return path;
}

KnowledgeResult<std::vector<Artifact>> prepare_artifacts(const GeneratedWriteRequest& request,
                                                         const PathLess& less) {
    std::vector<Artifact> artifacts;
    for (const auto& input : request.artifacts) {
        auto path = safe_path(input.path);
        if (!path) return Unexpected{path.error()};
        artifacts.push_back({std::move(*path), artifact_bytes(input), input.entity_id});
    }
    std::stable_sort(
        artifacts.begin(), artifacts.end(),
        [&less](const Artifact& a, const Artifact& b) { return less(a.path, b.path); });
    std::set<std::string> paths;
    for (const auto& artifact : artifacts) {
        if (!paths.insert(artifact.path).second) {
            return knowledge_failure(KnowledgeError::InvalidInput,
                                     "generated artifact paths must be unique");
        }
    }
    return artifacts;
}

KnowledgeResult<std::string> stage_files(const GeneratedWriteRequest& request,
                                         const fs::path& stage,
                                         const std::vector<Artifact>& artifacts,
                                         GeneratedManifest& manifest) {
    Json entries = Json::array();
    for (const auto& item : artifacts) {
        lapilli::fs::write_file(stage / from_utf8(item.path), item.bytes);
        const auto hash = sha256_digest(item.bytes);
        manifest.files.push_back({item.path, hash, item.entity_id});
        entries.push_back(
            {{"path", item.path}, {"contentHash", hash}, {"entityId", item.entity_id}});
    }
    const auto encoded = canonical_json(entries);
    if (!encoded) return Unexpected{encoded.error()};
    manifest.knowledge_head = request.knowledge_head;
    manifest.source_revision = request.source_revision;
    manifest.source_fingerprint = request.source_fingerprint;
    manifest.generator_schema = request.generator_schema;
    manifest.projection_schema = request.projection_schema;
    manifest.output_fingerprint = sha256_digest(*encoded);
    Json record = {{"schemaVersion", GeneratedManifest::kSchemaVersion},
                   {"generatorSchema", manifest.generator_schema},
                   {"projectionSchema", manifest.projection_schema},
                   {"knowledgeHead", nullptr},
                   {"sourceRevision", manifest.source_revision},
                   {"sourceFingerprint", manifest.source_fingerprint},
                   {"outputFingerprint", manifest.output_fingerprint},
                   {"files", entries}};
    if (manifest.knowledge_head) record["knowledgeHead"] = *manifest.knowledge_head;
    return canonical_json(record);
}

// Re-read the head first so its conflict takes precedence over source changes.
KnowledgeStatus check_revisions(const GeneratedWriteRequest& request) {
    if (request.read_current_knowledge_head) {
        auto head = request.read_current_knowledge_head();
        if (!head) return Unexpected{head.error()};
        if (*head != request.knowledge_head)
            return knowledge_failure(
                KnowledgeError::StaleRevision,
                "knowledge head changed while generated artifacts were staged");
    }
    if (request.read_current_source_revision) {
        auto revision = request.read_current_source_revision();
        if (!revision) return Unexpected{revision.error()};
        if (*revision != request.source_revision)
            return knowledge_failure(
                KnowledgeError::StaleRevision,
                "source revision changed while generated artifacts were staged");
    }
    return std::monostate{};
}

struct Changes {
    std::map<std::string, std::string> hashes;
    std::vector<std::string> stale;
    std::vector<BeforeImage> before;
};

KnowledgeResult<Json> read_previous_files(const fs::path& path) {
    const auto bytes = read_optional(path);
    Json files = Json::array();
    if (bytes) {
        const auto record = lapilli::json::parse(*bytes);
        if (!record.contains("schemaVersion") ||
            record.at("schemaVersion") != GeneratedManifest::kSchemaVersion ||
            !record.contains("files") || !record.at("files").is_array()) {
            return knowledge_failure(KnowledgeError::InvalidInput,
                                     "generated ownership manifest has an unsupported schema");
        }
        files = record.at("files");
    }
    return files;
}

// Validate every prior ownership claim before touching any managed file.
KnowledgeResult<Changes> plan_changes(const fs::path& root, const GeneratedWriteRequest& request,
                                      const std::vector<Artifact>& artifacts) {
    const auto path = root / "manifest.json";
    const auto files = read_previous_files(path);
    if (!files) return Unexpected{files.error()};
    auto status = check_revisions(request);
    if (!status) return Unexpected{status.error()};
    Changes changes;
    std::set<std::string> current;
    for (const auto& item : artifacts) current.insert(item.path);
    for (const auto& file : *files) {
        const auto& key = file.at("path").get_ref<const std::string&>();
        auto previous = safe_path(key);
        if (!previous) return Unexpected{previous.error()};
        changes.hashes[key] = file.value("contentHash", "");
        if (!current.contains(*previous)) changes.stale.push_back(std::move(*previous));
    }
    changes.before.push_back({path, read_optional(path)});
    for (const auto& item : artifacts) {
        const auto target = root / from_utf8(item.path);
        changes.before.push_back({target, read_optional(target)});
    }
    for (const auto& old : changes.stale) {
        const auto target = root / from_utf8(old);
        changes.before.push_back({target, read_optional(target)});
    }
    return changes;
}

void restore_images(const std::vector<BeforeImage>& before) {
    for (auto it = before.rbegin(); it != before.rend(); ++it) {
        if (it->bytes)
            lapilli::fs::write_file_atomic(it->path, *it->bytes);
        else {
            std::error_code ignored;
            fs::remove(it->path, ignored);
        }
    }
}

// A manifest hash alone cannot detect a user edit to an existing file.
void replace_files(const fs::path& root, const fs::path& stage,
                   const std::vector<Artifact>& artifacts, const Changes& changes,
                   GeneratedWriteResult& result) {
    for (const auto& item : artifacts) {
        const auto target = root / from_utf8(item.path);
        const auto previous = changes.hashes.find(item.path);
        if (previous != changes.hashes.end() && previous->second == sha256_digest(item.bytes) &&
            read_optional(target) == item.bytes) {
            result.unchanged.push_back(item.path);
        } else {
            fs::create_directories(target.parent_path());
            fs::rename(stage / from_utf8(item.path), target);
            result.written.push_back(item.path);
        }
    }
    for (const auto& old : changes.stale) {
        const auto target = root / from_utf8(old);
        if (read_optional(target)) {
            fs::remove(target);
            result.removed.push_back(old);
        }
    }
}

// Keep the rollback boundary identical for managed files and their manifest.
void commit_changes(const fs::path& root, const fs::path& stage,
                    const std::vector<Artifact>& artifacts, const Changes& changes,
                    const std::string& bytes, GeneratedWriteResult& result) {
    try {
        replace_files(root, stage, artifacts, changes, result);
        const auto manifest = root / "manifest.json";
        if (read_optional(manifest) != bytes) lapilli::fs::write_file_atomic(manifest, bytes);
    } catch (...) {
        restore_images(changes.before);
        throw;
    }
}

} // namespace

KnowledgeResult<GeneratedWriteResult> publish_artifacts(const GeneratedWriteRequest& request,
                                                        const PathLess& less) {
    const auto root =
        fs::absolute(from_utf8(request.generated_root.empty() ? "." : request.generated_root))
            .lexically_normal();
    fs::create_directories(root);
    const FileLock lock{root / ".anatomia.lock"};
    if (!lock.owns_lock())
        return knowledge_failure(KnowledgeError::Conflict,
                                 "generated root is locked: " + to_utf8(root));
    const auto artifacts = prepare_artifacts(request, less);
    if (!artifacts) return Unexpected{artifacts.error()};
    const StagingDirectory stage{root};
    GeneratedWriteResult result;
    auto bytes = stage_files(request, stage.stage_path(), *artifacts, result.manifest);
    if (!bytes) return Unexpected{bytes.error()};
    bytes->push_back('\n');
    const auto changes = plan_changes(root, request, *artifacts);
    if (!changes) return Unexpected{changes.error()};
    commit_changes(root, stage.stage_path(), *artifacts, *changes, *bytes, result);
    return result;
}
} // namespace anatomia::knowledge::detail
