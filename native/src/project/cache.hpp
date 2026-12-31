#pragma once

#include "cache/redis_text_store.hpp"
#include "cache/transcript.hpp"
#include "project/manager.hpp"

#include <map>
#include <set>

namespace anatomia::project {
// Summary data are portable. Live contexts containing graphs and trees stay in memory.
struct CachedSummary {
    std::string fingerprint;
    SummaryCounts counts;
};

[[nodiscard]] SummaryCounts summarize(const core::AnalysisContext& context);

// Lookups of built artifacts since the start of the process, as /api/analysis-cache shows them.
struct ResultCacheStatus {
    bool redis = false;
    std::size_t redis_hits = 0;
    std::size_t redis_misses = 0;
    std::size_t redis_writes = 0;
    std::size_t redis_errors = 0;
    std::size_t artifact_hits = 0;
    std::size_t artifact_misses = 0;
};

// Thread-safety: thread-compatible, non-reentrant. Each manager owns one cache.
class AnalysisCache {
public:
    using Context = ProjectManager::Context;
    AnalysisCache(std::optional<std::string> home, cache::ResolvedTranscript observer);
    [[nodiscard]] ProjectResult<std::string> dir_for(std::string_view id) const;
    [[nodiscard]] Context get_if_fresh(const std::string& id, const std::string& fingerprint);
    [[nodiscard]] std::shared_ptr<const core::PriorFiles> last_files(const std::string& id) const;
    [[nodiscard]] ProjectResult<SummaryCounts> put(const std::string& id,
                                                   const std::string& fingerprint,
                                                   const Context& context);
    void invalidate(const std::string& id) { entries_.erase(id); }
    [[nodiscard]] std::optional<CachedSummary> read_snapshot(const std::string& id) const;
    [[nodiscard]] std::size_t hits() const noexcept { return hits_; }
    [[nodiscard]] std::size_t misses() const noexcept { return misses_; }
    [[nodiscard]] const ResultCacheStatus& status() const noexcept { return status_; }
    [[nodiscard]] ProjectResult<Json> artifact(const std::string& id, std::string_view name,
                                               const std::string& fingerprint,
                                               const std::function<ProjectResult<Json>()>& build);

private:
    struct Entry {
        std::string fingerprint;
        Context context;
    };
    void persist(const std::string& path, const std::string& bytes);
    void redis_failure();
    void write_redis(const std::string& key, const std::string& bytes);
    std::optional<std::string> home_;
    cache::ResolvedTranscript observer_;
    cache::ResolvedResultRedis redis_;
    std::map<std::string, Entry> entries_;
    std::set<std::string> warned_;
    std::size_t hits_ = 0;
    std::size_t misses_ = 0;
    ResultCacheStatus status_;
};
} // namespace anatomia::project
