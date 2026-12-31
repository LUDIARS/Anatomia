// @spec cache/<projectId>/snapshot.json（増分解析キャッシュ）
#include "project/cache.hpp"

#include "dag/merkle.hpp"
#include "domains/core/warnings.hpp"
#include "project/paths.hpp"
#include "project/store.hpp"

#include <lapilli/fs.hpp>

#include <cerrno>
#include <chrono>
#include <format>
#include <iostream>

namespace anatomia::project {
namespace {
constexpr int kVersion = 7;
constexpr std::size_t kMaxJsonBytes = 0x1fffffe8;

std::string timestamp() {
    const auto now =
        std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    return std::format("{:%FT%T}Z", now);
}

Json counts(const domains::DomainHealthCounts& health) {
    return {
        {"detectedDomains", health.detected_domains},
        {"detectedCuratedDomains", health.detected_curated_domains},
        {"activeDomains", health.active_domains},
        {"builtinDomains", health.builtin_domains},
        {"expectedCuratedDomains",
         health.expected_curated_domains ? Json(*health.expected_curated_domains) : Json(nullptr)}};
}

Json encode(const domains::DomainWarning& warning) {
    const auto& detail = warning.details;
    auto body = counts(detail);
    body["threshold"] = detail.threshold;
    body["functionCount"] = detail.function_count;
    body["source"] =
        detail.source == domains::DomainWarning::Source::Taxonomy ? "taxonomy" : "analysis";
    return {{"code", warning.code == domains::DomainWarningCode::DomainCountZero
                         ? "domain-count-zero"
                         : "domain-count-low-vs-taxonomy"},
            {"severity", domains::DomainWarning::kSeverity},
            {"message", warning.message},
            {"details", std::move(body)}};
}

Json encode(const SummaryCounts& data) {
    return {{"files", data.files},        {"functions", data.functions},
            {"nodes", data.nodes},        {"edges", data.edges},
            {"domains", data.domains},    {"links", data.links},
            {"warnings", *data.warnings}, {"domainHealth", *data.domain_health}};
}

std::optional<Json> envelope(std::string_view raw) {
    try {
        auto data =
            lapilli::json::parse(raw, {.max_bytes = kMaxJsonBytes, .max_elements = kMaxJsonBytes});
        if (!data.contains("version") || data.at("version") != kVersion) return std::nullopt;
        return data;
    } catch (const lapilli::json::JsonError&) {
        // An unreadable optional cache entry is a miss.
        return std::nullopt;
    }
}

std::optional<std::string> read_cache(const std::string& path) {
    auto data = lapilli::fs::read_file(lapilli::fs::from_utf8(path), kMaxJsonBytes);
    if (data.status != lapilli::fs::ReadStatus::ok) return std::nullopt;
    return std::move(data.bytes);
}

std::string artifact_file(std::string_view name) {
    std::string result = "artifact-";
    for (auto unit : lapilli::text::to_utf16(name)) {
        const bool keep = (unit >= u'a' && unit <= u'z') || (unit >= u'A' && unit <= u'Z') ||
                          (unit >= u'0' && unit <= u'9') || unit == u'_' || unit == u'-';
        result += keep ? static_cast<char>(unit) : '_';
    }
    return result + ".json";
}

std::optional<Json> artifact_data(std::string_view bytes, const std::string& fingerprint) {
    const auto row = envelope(bytes);
    if (!row || !row->contains("data") || !row->contains("fingerprint") ||
        row->at("fingerprint") != fingerprint || row->at("data").is_null())
        return std::nullopt;
    return row->at("data");
}

std::string persistence_code(int error) {
    switch (error) {
        case EACCES: return "EACCES";
        case EPERM: return "EPERM";
        case ENOTDIR: return "ENOTDIR";
        case EROFS: return "EROFS";
        case ENOSPC: return "ENOSPC";
        case ENOENT: return "ENOENT";
        case EEXIST: return "EEXIST";
        default: return "UNKNOWN";
    }
}
} // namespace

SummaryCounts summarize(const core::AnalysisContext& context) {
    const auto& graph = context.graph.raw();
    SummaryCounts result;
    result.files = context.files.size();
    result.functions = context.functions.size();
    result.nodes = graph.nodes.size();
    for (const auto& [id, node] : graph.nodes) {
        if (const auto* edges = graph.adjacency.get(id)) result.edges += edges->size();
    }
    const auto detected = context.domains
                              ? std::span<const domains::DetectionResult>(*context.domains)
                              : std::span<const domains::DetectionResult>{};
    result.domains = detected.size();
    if (context.links) result.links = context.links->size();
    const auto health =
        domains::assess_domain_health({context.repo_path, context.functions, detected});
    auto& warnings = result.warnings.emplace();
    for (const auto& warning : health.warnings) warnings.push_back(encode(warning));
    auto& value = result.domain_health.emplace(counts(health));
    value["functionCount"] = health.function_count;
    value["warnings"] = warnings;
    return result;
}

AnalysisCache::AnalysisCache(std::optional<std::string> home, cache::ResolvedTranscript observer)
    : home_(std::move(home)),
      observer_(std::move(observer)),
      redis_(cache::resolve_result_redis()) {
    status_.redis = redis_ && *redis_;
}

ProjectResult<std::string> AnalysisCache::dir_for(std::string_view id) const {
    auto root = cache_root(home_);
    if (!root) return Unexpected{root.error()};
    return path::join(*root, id);
}

AnalysisCache::Context AnalysisCache::get_if_fresh(const std::string& id,
                                                   const std::string& fingerprint) {
    const auto it = entries_.find(id);
    const bool hit = it != entries_.end() && it->second.fingerprint == fingerprint;
    if (hit)
        ++hits_;
    else
        ++misses_;
    if (observer_.transcript) {
        const auto now = std::chrono::system_clock::now().time_since_epoch();
        observer_.transcript->record(
            {{"kind", "get"},
             {"ts", std::chrono::duration_cast<std::chrono::milliseconds>(now).count()},
             {"session", observer_.session},
             {"ns", "analysis"},
             {"hit", hit},
             {"key", fingerprint}});
    }
    return hit ? it->second.context : nullptr;
}

std::shared_ptr<const core::PriorFiles> AnalysisCache::last_files(const std::string& id) const {
    const auto it = entries_.find(id);
    if (it == entries_.end()) return {};
    auto prior = std::make_shared<core::PriorFiles>();
    for (const auto& file : it->second.context->files) prior->set(file.path, file);
    return prior;
}

void AnalysisCache::persist(const std::string& path_name, const std::string& bytes) {
    try {
        lapilli::fs::write_file(lapilli::fs::from_utf8(path_name), bytes);
    } catch (const lapilli::fs::FsError&) {
        const auto code = persistence_code(errno);
        if (warned_.insert(code).second)
            std::cerr << "[anatomia/cache] cache persistence failed; this analysis result will not "
                         "be reused ("
                      << code << ")\n";
    }
}

ProjectResult<SummaryCounts> AnalysisCache::put(const std::string& id,
                                                const std::string& fingerprint,
                                                const Context& context) {
    if (!context || core::is_partial_scope(context->partial))
        return Unexpected{ProjectError{"a full analysis is required for snapshot persistence"}};
    auto dir = dir_for(id);
    if (!dir) return Unexpected{dir.error()};
    std::vector<std::optional<std::string>> hashes;
    for (const auto& file : context->files)
        if (file.hash) hashes.push_back(file.hash);
    std::string merkle;
    if (!hashes.empty()) {
        auto digest = dag::repo_hash(hashes);
        if (!digest)
            return Unexpected{ProjectError{digest.error() == dag::HashError::invalid_hex
                                               ? "invalid hexadecimal hash"
                                               : "SHA-256 failed"}};
        merkle = std::move(*digest);
    }
    entries_.insert_or_assign(id, Entry{fingerprint, context});
    auto summary = summarize(*context);
    const Json snap = {{"version", kVersion},        {"projectId", id},
                       {"fingerprint", fingerprint}, {"merkleHash", merkle},
                       {"fileCount", summary.files}, {"functionCount", summary.functions},
                       {"summary", encode(summary)}, {"analyzedAt", timestamp()}};
    persist(path::join(*dir, "snapshot.json"), lapilli::json::stringify(snap, 2) + "\n");
    return summary;
}

std::optional<CachedSummary> AnalysisCache::read_snapshot(const std::string& id) const {
    const auto dir = dir_for(id);
    if (!dir) return std::nullopt;
    const auto bytes = read_cache(path::join(*dir, "snapshot.json"));
    if (!bytes) return std::nullopt;
    const auto snap = envelope(*bytes);
    if (!snap) return std::nullopt;
    try {
        const auto& value = snap->at("summary");
        if (!value.at("domainHealth").is_object()) return std::nullopt;
        CachedSummary result;
        snap->at("fingerprint").get_to(result.fingerprint);
        auto& s = result.counts;
        value.at("files").get_to(s.files);
        value.at("functions").get_to(s.functions);
        value.at("nodes").get_to(s.nodes);
        value.at("edges").get_to(s.edges);
        value.at("domains").get_to(s.domains);
        value.at("links").get_to(s.links);
        if (value.contains("warnings")) value.at("warnings").get_to(s.warnings.emplace());
        s.domain_health = value.at("domainHealth");
        return result;
    } catch (const Json::exception&) {
        return std::nullopt;
    }
}

void AnalysisCache::redis_failure() {
    ++status_.redis_errors;
    if (warned_.insert("redis").second)
        std::cerr << "[anatomia/cache] Redis result cache unavailable; using disk fallback (see "
                     "/api/analysis-cache)\n";
}

void AnalysisCache::write_redis(const std::string& key, const std::string& bytes) {
    if (!*redis_) return;
    if ((*redis_)->set(key, bytes))
        ++status_.redis_writes;
    else
        redis_failure();
}

ProjectResult<Json> AnalysisCache::artifact(const std::string& id, std::string_view name,
                                            const std::string& fingerprint,
                                            const std::function<ProjectResult<Json>()>& build) {
    if (!redis_) return Unexpected{ProjectError{redis_.error()}};
    const auto dir = dir_for(id);
    if (!dir) return Unexpected{dir.error()};
    const auto file = path::join(*dir, artifact_file(name));
    std::string key;
    if (*redis_) {
        auto root = cache_root(home_);
        if (!root) return Unexpected{root.error()};
        const auto absolute = path::resolve(*root);
        if (!absolute)
            return Unexpected{ProjectError{std::string{node_path::to_string(absolute.error())}}};
        auto digest = dag::sha256_hex(
            lapilli::json::stringify(Json::array({*absolute, id, name, fingerprint, kVersion})));
        if (!digest) return Unexpected{ProjectError{"artifact key digest failed"}};
        key = "anatomia:result:v1:" + *digest;
        const auto raw = (*redis_)->get(key);
        auto hit = raw && *raw ? artifact_data(**raw, fingerprint) : std::nullopt;
        if (hit) {
            ++status_.redis_hits;
            ++status_.artifact_hits;
            return std::move(*hit);
        }
        // A reply which is not JSON counts as a failure of the store.
        if (!raw || (*raw && !lapilli::json::try_parse(**raw)))
            redis_failure();
        else
            ++status_.redis_misses;
    }
    if (const auto raw = read_cache(file)) {
        if (auto hit = artifact_data(*raw, fingerprint)) {
            ++status_.artifact_hits;
            write_redis(key, *raw);
            return std::move(*hit);
        }
    }
    ++status_.artifact_misses;
    auto data = build();
    if (!data) return Unexpected{data.error()};
    try {
        const auto bytes = lapilli::json::stringify({{"version", kVersion},
                                                     {"fingerprint", fingerprint},
                                                     {"builtAt", timestamp()},
                                                     {"data", *data}});
        persist(file, bytes);
        write_redis(key, bytes);
    } catch (const lapilli::json::JsonError& error) {
        return Unexpected{ProjectError{error.what()}};
    }
    return data;
}
} // namespace anatomia::project
