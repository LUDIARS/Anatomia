#include "supply/plan/duplicates.hpp"

#include "core/analyze.hpp"
#include "supply/plan/detail.hpp"
#include "supply/relevance.hpp"

#include <lapilli/js_math.hpp>

namespace anatomia::supply {
namespace {
constexpr double kMinScore = 0.34;
constexpr std::size_t kMaxDuplicates = 5;

std::set<std::string> token_set(std::string_view text) {
    const auto tokens = tokenize_relevance_text(text);
    return {tokens.begin(), tokens.end()};
}
} // namespace

SymbolIndex::SymbolIndex(const PlanRepo& repo) {
    for (const auto& file : repo.ctx->files) {
        const auto path = repo_relative(repo.repo_path, file.path);
        add(std::string{map::detail::last_segment(path)}, path);
        if (file.types)
            for (const auto& type : *file.types) add(type.name, path);
    }
    for (const auto& fn : repo.ctx->functions)
        add(fn.name, repo_relative(repo.repo_path, fn.source_range.file_path));
}

void SymbolIndex::add(const std::string& name, const std::string& path) {
    entries_.push_back({name, path, token_set(name)});
}

std::vector<PlanDuplicate> find_duplicates(const SymbolIndex& symbols, const DuplicateQuery& query,
                                           const lapilli::OrderedSet<std::string>& own_files) {
    auto text = query.responsibility;
    for (const auto& type : query.needed_types) text += " " + type;
    const auto tokens = token_set(text);
    std::vector<PlanDuplicate> out;
    if (tokens.empty()) return out;
    for (const auto& entry : symbols.entries_) {
        if (own_files.has(entry.path)) continue;
        const auto matches = std::ranges::count_if(
            tokens, [&](const auto& token) { return entry.tokens.contains(token); });
        const auto score = static_cast<double>(matches) / static_cast<double>(tokens.size());
        if (score < kMinScore) continue;
        out.push_back({entry.name, entry.path, lapilli::js_math::js_round(score * 100) / 100});
    }
    std::ranges::stable_sort(out, [](const PlanDuplicate& a, const PlanDuplicate& b) {
        if (a.score != b.score) return a.score > b.score;
        const auto order = plan_detail::compare(a.name, b.name);
        return order != 0 ? order < 0 : plan_detail::compare(a.path, b.path) < 0;
    });
    if (out.size() > kMaxDuplicates) out.resize(kMaxDuplicates);
    return out;
}

std::vector<PlanDuplicate> find_duplicates(const PlanRepo& repo, const DuplicateQuery& query,
                                           const lapilli::OrderedSet<std::string>& own_files) {
    return find_duplicates(SymbolIndex{repo}, query, own_files);
}
} // namespace anatomia::supply
