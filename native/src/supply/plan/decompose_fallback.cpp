#include "supply/plan/decompose_fallback.hpp"

#include "supply/detectors.hpp"
#include "supply/plan/detail.hpp"

#include <map>

namespace anatomia::supply {
namespace {
constexpr std::size_t kTopPerRepo = 3;
} // namespace

Decomposition decompose_deterministically(std::string_view task, std::span<const PlanRepo> repos,
                                          std::span<const PlanDomainCandidate> candidates) {
    Decomposition out;
    const std::string subject{task};
    for (const auto& repo : repos) {
        std::map<std::string, std::string> declared;
        for (const auto& candidate : candidates)
            if (candidate.repo == repo.id)
                declared.insert_or_assign(candidate.name, candidate.description);
        const auto scored = score_domains(*repo.ctx, task);
        if (scored.empty()) {
            out.unresolved.push_back(
                {repo.id, subject,
                 declared.empty() ? "このリポジトリにドメイン定義 (spec/domains) がありません"
                                  : "task に対応するドメインを決定的検出で特定できませんでした"});
            out.questions.push_back(
                "[" + repo.id + "] 「" + subject +
                "」はどのドメインに着地しますか (決定的検出では特定できませんでした)。");
            continue;
        }
        for (std::size_t at = 0; at < std::min(kTopPerRepo, scored.size()); ++at) {
            const auto found = declared.find(scored[at].name);
            DecomposedItem item;
            item.repo = repo.id;
            item.domain = scored[at].name;
            item.responsibility = found == declared.end() ? item.domain : found->second;
            item.depends_on.emplace();
            out.items.push_back(std::move(item));
        }
    }
    return out;
}
} // namespace anatomia::supply
