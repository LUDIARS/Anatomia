#include "map/project_roots.hpp"

#include "map/bundle.hpp"
#include "map/detail.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <system_error>

namespace anatomia::map {
namespace {
namespace fs = std::filesystem;
struct Entry {
    std::size_t at;
    std::string id;
    bool main;
};
bool generated_id(std::string_view id) {
    constexpr std::size_t kSuffixLength = 13;
    if (id.size() < kSuffixLength) return false;
    auto suffix = id.substr(id.size() - kSuffixLength);
    return suffix.front() == '-' && suffix.find_first_not_of("0123456789abcdef", 1) == suffix.npos;
}
bool representative(const Entry& a, const Entry& b) {
    if (a.main != b.main) return a.main;
    if (generated_id(a.id) != generated_id(b.id)) return !generated_id(a.id);
    const auto left = lapilli::text::js_length(a.id);
    const auto right = lapilli::text::js_length(b.id);
    if (left != right) return left < right;
    return detail::text_value(js::locale_compare(a.id, b.id)) < 0;
}
// A local filesystem probe for standalone caches. A registry with worktrees
// supplies the common checkout identity through LoadBundleOptions::probe.
ProjectRootProbe local_probe(std::string_view root) {
    std::error_code error;
    const auto path = fs::canonical(lapilli::fs::from_utf8(root), error);
    if (error) return {DeadRootReason::Missing, {}, true};
    fs::directory_iterator it(path, error);
    for (; !error && it != fs::directory_iterator{}; it.increment(error)) {
        if (it->path().filename() != ".anatomia")
            return {std::nullopt, lapilli::fs::to_posix(path), true};
    }
    return {error ? DeadRootReason::Missing : DeadRootReason::Emptied, {}, true};
}
void note(NormalizedSources& result, const std::string& label,
          const std::vector<std::string>& ids) {
    if (!ids.empty())
        result.notes.push_back(label + " (" + std::to_string(ids.size()) +
                               " 件: " + lapilli::text::js_join(ids, ", ") + ")。");
}
void add_live(lapilli::OrderedMap<std::string, std::vector<Entry>>& groups,
              const ProjectRootProbe& probe, Entry entry) {
    if (auto* group = groups.get(probe.key))
        group->push_back(std::move(entry));
    else
        groups.set(probe.key, {entry});
}
void choose_roots(lapilli::OrderedMap<std::string, std::vector<Entry>>& groups,
                  NormalizedSources& result, std::vector<std::string>& folded) {
    for (auto& pair : groups) {
        auto& group = pair.second;
        std::stable_sort(group.begin(), group.end(), representative);
        result.positions.push_back(group.front().at);
        for (std::size_t at = 1; at < group.size(); ++at)
            folded.push_back(group[at].id + " → " + group.front().id);
    }
    std::ranges::sort(result.positions);
}
} // namespace
MapResult<NormalizedSources> normalize_map_sources(std::span<const MapProjectSource> sources,
                                                   const LoadBundleOptions& options) noexcept {
    return detail::checked([&] {
        NormalizedSources result;
        std::vector<std::string> missing, empty, folded;
        lapilli::OrderedMap<std::string, std::vector<Entry>> groups;
        for (std::size_t at = 0; at < sources.size(); ++at) {
            const auto& source = sources[at];
            const auto probe =
                options.probe ? options.probe(source.root_path) : local_probe(source.root_path);
            if (probe.dead) {
                (*probe.dead == DeadRootReason::Missing ? missing : empty).push_back(source.id);
                continue;
            }
            add_live(groups, probe, {at, source.id, probe.is_main_checkout});
        }
        choose_roots(groups, result, folded);
        note(result, "索引から除外: root が存在しません", missing);
        note(result, "索引から除外: root に .anatomia 以外が残っていません", empty);
        note(result, "同一リポジトリの重複登録を集約", folded);
        return result;
    });
}
} // namespace anatomia::map
