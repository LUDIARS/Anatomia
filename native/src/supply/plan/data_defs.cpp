#include "supply/plan/data_defs.hpp"

#include "core/analyze.hpp"
#include "supply/plan/detail.hpp"
#include "supply/plan/public_api.hpp"

#include <set>

namespace anatomia::supply {
namespace {
// Separate budgets keep a domain with many types from hiding its entry points.
constexpr std::size_t kMaxTypes = 8;
constexpr std::size_t kMaxFunctions = 6;

bool by_name_then_path(const PlanDataDef& a, const PlanDataDef& b) {
    const auto order = plan_detail::compare(a.name, b.name);
    return order != 0 ? order < 0 : plan_detail::compare(a.path, b.path) < 0;
}

// Append the first `limit` distinct definitions.
void append_distinct(std::vector<PlanDataDef>& out, std::vector<PlanDataDef> defs,
                     std::size_t limit) {
    std::set<std::pair<std::string, std::string>> seen;
    for (auto& def : defs) {
        if (seen.size() == limit) return;
        if (seen.emplace(def.name, def.path).second) out.push_back(std::move(def));
    }
}

struct RankedDef {
    PlanDataDef def;
    std::size_t references;
};

std::vector<PlanDataDef> collect(const PlanRepo& repo, std::string_view domain,
                                 const PlanDomainCandidate* candidate) {
    const auto files = domain_files(repo, domain, candidate);
    std::vector<PlanDataDef> types;
    for (const auto& file : repo.ctx->files) {
        const auto rel = repo_relative(repo.repo_path, file.path);
        if (!file.types || !files.has(rel)) continue;
        for (const auto& type : *file.types)
            types.push_back({PlanDataDef::Kind::Type, type.name, rel});
    }
    std::vector<RankedDef> functions;
    for (const auto& fn : repo.ctx->functions) {
        auto rel = repo_relative(repo.repo_path, fn.source_range.file_path);
        if (!files.has(rel) || !is_public_api_name(fn.name)) continue;
        const auto references = fn.id ? repo.ctx->graph.fan_counts(*fn.id).fan_in : 0;
        functions.push_back({{PlanDataDef::Kind::Function, fn.name, std::move(rel)}, references});
    }
    std::ranges::stable_sort(types, by_name_then_path);
    std::ranges::stable_sort(functions, [](const RankedDef& a, const RankedDef& b) {
        return a.references != b.references ? a.references > b.references
                                            : by_name_then_path(a.def, b.def);
    });
    std::vector<PlanDataDef> ranked;
    for (auto& entry : functions) ranked.push_back(std::move(entry.def));
    std::vector<PlanDataDef> out;
    append_distinct(out, std::move(types), kMaxTypes);
    append_distinct(out, std::move(ranked), kMaxFunctions);
    return out;
}
} // namespace

// The implementors alone miss a header without a function, and the declared paths alone miss a
// domain whose membership is expressed by name.
lapilli::OrderedSet<std::string> domain_files(const PlanRepo& repo, std::string_view domain,
                                              const PlanDomainCandidate* candidate) {
    lapilli::OrderedSet<std::string> files;
    std::set<std::string> implementors;
    if (repo.ctx->domains) {
        const auto found =
            std::ranges::find(*repo.ctx->domains, domain, &domains::DetectionResult::domain);
        if (found != repo.ctx->domains->end())
            for (const auto& anchor : found->implementors) implementors.insert(anchor.value);
    }
    for (const auto& fn : repo.ctx->functions)
        if (fn.id && implementors.contains(fn.id->value))
            files.add(repo_relative(repo.repo_path, fn.source_range.file_path));
    if (!candidate) return files;
    for (const auto& source : candidate->path_patterns) {
        // The ontology loader has already reported a broken pattern. It only narrows the set.
        auto pattern = js::Regex::compile(source);
        if (!pattern) continue;
        for (const auto& file : repo.ctx->files) {
            const auto rel = repo_relative(repo.repo_path, file.path);
            const auto matched = pattern->test(rel);
            if (matched && *matched) files.add(rel);
        }
    }
    return files;
}

SupplyResult<std::vector<PlanDataDef>> collect_data_defs(const PlanRepo& repo,
                                                         std::string_view domain,
                                                         const PlanDomainCandidate* candidate) {
    return plan_detail::checked(SupplyError::Plan,
                                [&] { return collect(repo, domain, candidate); });
}
} // namespace anatomia::supply
