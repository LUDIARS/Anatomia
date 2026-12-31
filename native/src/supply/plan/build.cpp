#include "supply/plan/build.hpp"

#include "domains/program/config.hpp"
#include "map/types.hpp"
#include "supply/plan/data_defs.hpp"
#include "supply/plan/detail.hpp"
#include "supply/plan/duplicates.hpp"
#include "supply/plan/exemplar.hpp"
#include "supply/plan/layer_warnings.hpp"
#include "supply/plan/store.hpp"

#include <lapilli/text.hpp>

#include <map>

namespace anatomia::supply {
namespace {
using Strings = std::vector<std::string>;
using Candidates = std::vector<PlanDomainCandidate>;

const PlanDomainCandidate* find_candidate(const Candidates& candidates, std::string_view repo,
                                          std::string_view domain) {
    const auto found = std::ranges::find_if(candidates, [&](const PlanDomainCandidate& entry) {
        return entry.repo == repo && entry.name == domain;
    });
    return found == candidates.end() ? nullptr : &*found;
}

// The ids of the pieces, and the way from an id that the model chose to ours.
struct ItemIds {
    Strings ids;
    std::map<std::string, std::string> by_source;

    explicit ItemIds(const std::vector<DecomposedItem>& pieces) {
        std::map<std::string, std::size_t> used;
        for (const auto& piece : pieces) {
            auto id = piece.repo + "/" + piece.domain;
            // A repeated pair gets a suffix, so that an id stays unique inside one plan.
            const auto seen = ++used[id];
            if (seen > 1) id += "#" + std::to_string(seen);
            if (piece.source_id) by_source.try_emplace(*piece.source_id, id);
            ids.push_back(std::move(id));
        }
    }

    // Only references to a piece of this plan survive. A dangling id would produce a layer
    // warning about an item that nobody planned.
    [[nodiscard]] Strings resolve(const DecomposedItem& piece, const std::string& own) const {
        Strings out;
        for (const auto& reference : piece.depends_on.value_or(Strings{})) {
            const auto mapped = by_source.find(reference);
            const auto& id = mapped == by_source.end() ? reference : mapped->second;
            if (id != own && std::ranges::contains(ids, id)) (void)plan_detail::add_unique(out, id);
        }
        std::ranges::sort(out, plan_detail::Utf16Less{});
        return out;
    }
};

struct Pipeline {
    std::string_view task;
    std::span<const PlanRepo> repos;
    const BuildPlanOptions& options;
    Candidates candidates;
    Plan plan;

    // The plan says which path produced it, instead of presenting the weaker one as the same.
    Decomposition decompose() {
        const auto fallback = [&](std::string note) {
            plan.notes.push_back(std::move(note));
            return decompose_deterministically(task, repos, candidates);
        };
        plan.source = PlanSource::Deterministic;
        if (options.no_llm.value_or(false))
            return fallback("--no-llm 指定のため決定的検出のみで分解しました。");
        if (candidates.empty())
            return fallback("ドメイン定義が 1 件も無いため LLM 分解を行いませんでした。");
        auto answer =
            decompose_with_llm(task, candidates, options.llm.value_or(LlmDecomposeOptions{}));
        if (!answer)
            return fallback("LLM 分解に失敗したため決定的検出にフォールバックしました: " +
                            answer.error().message);
        plan.source = PlanSource::Llm;
        return std::move(answer).value();
    }

    // The hints are additive. A hinted domain that a covered repository declares becomes an item
    // even when the decomposition missed it, and nothing is dropped for it.
    void apply_hints(Decomposition& decomposition) {
        constexpr std::size_t kShownHits = 3;
        const auto& hints = *options.map_hints;
        std::ranges::copy(hints.questions, std::back_inserter(decomposition.questions));
        std::ranges::copy(hints.notes, std::back_inserter(plan.notes));
        Strings shown;
        if (hints.hits)
            for (const auto& hit : *hints.hits)
                if (shown.size() < kShownHits)
                    shown.push_back(hit.project + "/" + hit.core_domain.value_or(hit.name));
        if (!shown.empty())
            plan.notes.push_back("ドメインマップ検索の上位: " +
                                 lapilli::text::js_join(shown, ", "));
        Strings added;
        for (const auto& target : hints.targets) {
            const auto* candidate = find_candidate(candidates, target.project, target.domain);
            if (!candidate ||
                std::ranges::any_of(decomposition.items, [&](const DecomposedItem& item) {
                    return item.repo == candidate->repo && item.domain == candidate->name;
                }))
                continue;
            DecomposedItem item;
            item.repo = candidate->repo;
            item.domain = candidate->name;
            item.responsibility =
                candidate->description.empty() ? candidate->name : candidate->description;
            decomposition.items.insert(decomposition.items.begin(), std::move(item));
            added.push_back(candidate->repo + "/" + candidate->name);
        }
        if (!added.empty())
            plan.notes.push_back("ドメインマップの命中から追加した着地候補: " +
                                 lapilli::text::js_join(added, ", "));
    }

    PlanItem enrich(const DecomposedItem& piece, const PlanRepo& repo, const SymbolIndex& symbols) {
        PlanItem item;
        item.repo = piece.repo;
        item.domain = piece.domain;
        item.status = piece.status;
        item.responsibility = piece.responsibility;
        item.planned_paths = piece.planned_paths;
        item.needed_types = piece.needed_types;
        item.new_domain = piece.new_domain;
        if (options.ux_critical_domains)
            if (const auto* critical = options.ux_critical_domains->get(piece.repo))
                item.ux_critical = std::ranges::contains(*critical, piece.domain);
        const auto* candidate = find_candidate(candidates, piece.repo, piece.domain);
        if (candidate)
            item.owned_path_patterns = candidate->path_patterns;
        else if (piece.new_domain)
            for (const auto& row : piece.new_domain->membership)
                item.owned_path_patterns.push_back(row.path_pattern);
        lapilli::OrderedSet<std::string> own_files;
        if (piece.status == PlanStatus::Existing) {
            own_files = domain_files(repo, piece.domain, candidate);
            item.exemplar = plan_detail::require(
                find_exemplar(repo, piece.domain, {.task = std::string{task}}));
            // The layer of the exemplar is where a new implementation goes. The majority layer
            // of a domain can be somewhere else, such as vendored code.
            item.layer = item.exemplar && item.exemplar->layer ? item.exemplar->layer
                                                               : domain_layer(repo, piece.domain);
            item.data_defs = plan_detail::require(collect_data_defs(repo, piece.domain, candidate));
        }
        item.duplicates =
            find_duplicates(symbols, {piece.responsibility, piece.needed_types}, own_files);
        return item;
    }

    void add_items(const Decomposition& decomposition) {
        const ItemIds ids{decomposition.items};
        std::map<std::string, SymbolIndex> symbols;
        for (std::size_t at = 0; at < decomposition.items.size(); ++at) {
            const auto& piece = decomposition.items[at];
            // A repeated project id resolves to its last registration, as in a JavaScript Map.
            const auto repo = std::ranges::find_last(repos, piece.repo, &PlanRepo::id);
            if (repo.empty()) continue;
            const auto index = symbols.try_emplace(piece.repo, repo.front()).first;
            auto item = enrich(piece, repo.front(), index->second);
            item.id = ids.ids[at];
            item.depends_on = ids.resolve(piece, item.id);
            plan.items.push_back(std::move(item));
        }
    }

    // Each repository judges its own items by its own layer declaration.
    void check_layers() {
        for (const auto& repo : repos) {
            const auto config =
                plan_detail::require(domains::load_program_domain_config(repo.repo_path));
            std::vector<PlanItem> own;
            std::ranges::copy_if(plan.items, std::back_inserter(own),
                                 [&](const PlanItem& item) { return item.repo == repo.id; });
            auto analysis = build_plan_layer_warnings(own, config);
            std::ranges::move(analysis.warnings, std::back_inserter(plan.layer_warnings));
            std::ranges::move(analysis.unresolved, std::back_inserter(plan.unresolved));
        }
    }

    Plan run() {
        candidates = plan_detail::require(collect_all_candidates(repos));
        auto decomposition = decompose();
        if (options.map_hints) apply_hints(decomposition);
        if (plan.source == PlanSource::Deterministic && decomposition.items.size() > 1)
            plan.notes.emplace_back(kDependencyLimitNote);
        add_items(decomposition);
        plan.unresolved = std::move(decomposition.unresolved);
        check_layers();
        for (auto& question : decomposition.questions)
            (void)plan_detail::add_unique(plan.questions, std::move(question));
        plan.task = task;
        for (const auto& repo : repos) plan.repos.push_back(repo.id);
        plan.task_hash = plan_detail::require(plan_hash(task, plan.repos));
        plan.generated_at =
            plan_detail::iso(options.now ? options.now() : std::chrono::system_clock::now());
        return std::move(plan);
    }
};
} // namespace

SupplyResult<Plan> build_plan(std::string_view task, std::span<const PlanRepo> repos,
                              const BuildPlanOptions& options) {
    return plan_detail::checked(SupplyError::Plan,
                                [&] { return Pipeline{task, repos, options, {}, {}}.run(); });
}
} // namespace anatomia::supply
