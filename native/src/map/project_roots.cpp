#include "map/project_roots.hpp"

#include "branch/git.hpp"
#include "map/bundle.hpp"
#include "map/detail.hpp"
#include "obs/mutex.hpp"
#include "obs/vestigium.hpp"
#include "project/paths.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <map>
#include <set>
#include <string_view>
#include <system_error>

namespace anatomia::map {
namespace {
namespace fs = std::filesystem;
constexpr std::string_view kCacheDir = ".anatomia";
constexpr double kProbeCacheMs = 30'000;

struct Entry {
    std::size_t at;
    std::string id;
    bool main;
};
struct Removed {
    std::vector<std::string> missing, emptied, folded;
};
struct Memo {
    obs::Mutex mutex;
    std::map<TextKey, std::pair<double, ProjectRootProbe>> probes
        __attribute__((guarded_by(mutex)));
    std::set<TextKey> reported __attribute__((guarded_by(mutex)));
};
Memo& memo() {
    static Memo value;
    return value;
}

// The main checkout, then a readable id, then the shorter and earlier id.
bool representative(const Entry& a, const Entry& b) {
    if (a.main != b.main) return a.main;
    if (is_generated_project_id(a.id) != is_generated_project_id(b.id))
        return !is_generated_project_id(a.id);
    const auto left = lapilli::text::js_length(a.id);
    const auto right = lapilli::text::js_length(b.id);
    if (left != right) return left < right;
    return detail::compare(a.id, b.id) < 0;
}

// Windows paths are case-insensitive. POSIX paths are not necessarily so.
std::string comparable(std::string_view path) {
#ifdef _WIN32
    return detail::text_value(js::to_lower(path));
#else
    return std::string{path};
#endif
}

// The path inside the checkout is part of the identity: two packages of one repository are
// different analysis scopes.
std::string identity_key(std::string_view path, const std::optional<branch::RepoRoots>& roots) {
    auto canonical = project::slashes(std::string{path});
    while (canonical.ends_with('/')) canonical.pop_back();
    if (!roots) return comparable(canonical);
    const auto within = project::path::relative(roots->worktree, canonical);
    if (!within) throw std::runtime_error(std::string{node_path::to_string(within.error())});
    return comparable(roots->main) + '\0' + comparable(project::slashes(*within));
}

std::optional<DeadRootReason> dead_reason(const fs::path& path) {
    std::error_code error;
    if (!fs::is_directory(path, error)) return DeadRootReason::Missing;
    fs::directory_iterator it(path, error);
    for (; !error && it != fs::directory_iterator{}; it.increment(error))
        if (lapilli::fs::to_utf8(it->path().filename()) != kCacheDir) return std::nullopt;
    return error ? DeadRootReason::Missing : DeadRootReason::Emptied;
}

ProjectRootProbe probe_root(std::string_view root_path) {
    const auto resolved = project::path::resolve(root_path);
    if (!resolved) throw std::runtime_error(std::string{node_path::to_string(resolved.error())});
    const auto native = lapilli::fs::from_utf8(*resolved);
    if (const auto dead = dead_reason(native))
        return {dead, identity_key(*resolved, std::nullopt), true};
    // Git answers with the link-resolved spelling. A symlinked root would otherwise never sit
    // inside the worktree that Git reports.
    const auto path = lapilli::fs::to_utf8(fs::canonical(native));
    const auto roots = branch::resolve_repo_roots(path);
    const auto known = roots ? *roots : std::nullopt;
    return {std::nullopt, identity_key(path, known),
            !known || comparable(known->worktree) == comparable(known->main)};
}

double wall_clock_ms() {
    return std::chrono::duration<double, std::milli>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

ProjectRootProbe memoized_probe(const std::string& root, const LoadBundleOptions& options) {
    const auto now = options.now_ms ? options.now_ms() : wall_clock_ms();
    const auto ttl = std::max(0.0, options.probe_cache_ms.value_or(kProbeCacheMs));
    auto& state = memo();
    {
        const obs::LockGuard lock(state.mutex);
        const auto found = state.probes.find({root});
        if (found != state.probes.end() && now - found->second.first < ttl)
            return found->second.second;
    }
    auto value = probe_root(root);
    const obs::LockGuard lock(state.mutex);
    state.probes.insert_or_assign({root}, std::pair{now, value});
    return value;
}

void note(std::vector<std::string>& notes, const std::string& label,
          const std::vector<std::string>& ids) {
    if (ids.empty()) return;
    notes.push_back(label + " (" + std::to_string(ids.size()) +
                    " 件: " + lapilli::text::js_join(ids, ", ") + ")。");
}

// Once per distinct outcome, not once per search.
void report(const std::vector<std::string>& notes, const Removed& removed) {
    if (notes.empty()) return;
    auto& state = memo();
    {
        const obs::LockGuard lock(state.mutex);
        if (!state.reported.insert({lapilli::text::js_join(notes, "\n")}).second) return;
    }
    for (const auto& text : notes) obs::vg_console("warn", "[anatomia] domain-map: " + text);
    // Counts only. A registry root is an absolute local path, often with a user name in it.
    obs::vg_write("warn", "domain-map registry normalised",
                  {{"missing", removed.missing.size()},
                   {"emptied", removed.emptied.size()},
                   {"folded", removed.folded.size()}});
}

NormalizedSources normalize(std::span<const MapProjectSource> sources,
                            const LoadBundleOptions& options) {
    NormalizedSources result;
    Removed removed;
    lapilli::OrderedMap<TextKey, std::vector<Entry>> groups;
    for (std::size_t at = 0; at < sources.size(); ++at) {
        const auto& source = sources[at];
        const auto probe = options.probe ? options.probe(source.root_path)
                                         : memoized_probe(source.root_path, options);
        if (probe.dead) {
            (*probe.dead == DeadRootReason::Missing ? removed.missing : removed.emptied)
                .push_back(source.id);
            continue;
        }
        if (!groups.has({probe.key})) groups.set({probe.key}, {});
        groups.get({probe.key})->push_back({at, source.id, probe.is_main_checkout});
    }
    for (auto& [key, group] : groups) {
        std::ranges::stable_sort(group, representative);
        result.positions.push_back(group.front().at);
        for (std::size_t at = 1; at < group.size(); ++at)
            removed.folded.push_back(group[at].id + " → " + group.front().id);
    }
    std::ranges::sort(result.positions);
    note(result.notes, "索引から除外: root が存在しません", removed.missing);
    note(result.notes, "索引から除外: root に .anatomia 以外が残っていません", removed.emptied);
    note(result.notes, "同一リポジトリの重複登録を集約", removed.folded);
    report(result.notes, removed);
    return result;
}
} // namespace

bool is_generated_project_id(std::string_view id) noexcept {
    constexpr std::size_t kSuffixLength = 13;
    if (id.size() < kSuffixLength) return false;
    id.remove_prefix(id.size() - kSuffixLength);
    return id.front() == '-' && id.find_first_not_of("0123456789abcdef", 1) == id.npos;
}
void clear_project_root_memo() noexcept {
    auto& state = memo();
    const obs::LockGuard lock(state.mutex);
    state.probes.clear();
    state.reported.clear();
}
MapResult<ProjectRootProbe> probe_project_root(std::string_view root_path) noexcept {
    return detail::checked(probe_root, root_path);
}
MapResult<NormalizedSources> normalize_map_sources(std::span<const MapProjectSource> sources,
                                                   const LoadBundleOptions& options) noexcept {
    return detail::checked(normalize, sources, options);
}
} // namespace anatomia::map
