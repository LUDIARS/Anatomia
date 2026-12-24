// Domain: supply-verify
#include "core/bundle.hpp"
#include "core/verdict.hpp"
#include "providers/types.hpp"
#include "supply/bundle.hpp"
#include "supply/cache.hpp"
#include "supply/detectors.hpp"
#include "supply/gates/convention_drift.hpp"
#include "supply/gates/coupling_delta.hpp"
#include "supply/gates/duplication.hpp"
#include "supply/gates/plan_conformance.hpp"
#include "supply/gates/rule_conformance.hpp"
#include "supply/gates/spec_linkage.hpp"
#include "supply/hotspots.hpp"
#include "supply/katakana_latin.hpp"
#include "supply/plan/index.hpp"
#include "supply/plan/plan_cli.hpp"
#include "supply/relevance.hpp"
#include "supply/verify.hpp"
#include "supply/verify_inputs.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/test/check.hpp>

#include <concepts>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::supply {

static_assert(kBundleCacheVersion == "4");
static_assert(std::same_as<BundleCache, cache::ICacheStore>);
static_assert(std::same_as<decltype(core::VerifyOptions::card_cache), cache::ICacheStore*>);
static_assert(std::same_as<decltype(core::VerifyOptions::embedding_cache),
                           std::shared_ptr<cache::ICacheStore>>);

// These are unevaluated consumer calls. No business implementation is linked by the header tests.
static_assert(requires(const core::AnalysisContext& ctx, const core::BundleRequest& req,
                       const core::VerifyOptions& opts, cache::ICacheStore* bundle_store,
                       const DiffInput& input, const DuplicationDeps& deps, const LandingTask& task,
                       const LandingInjections& injections, const Plan& plan,
                       const BundleInputs& bundle, const std::vector<NodeMetrics>& metrics) {
    { core::build_context_bundle(ctx, req) } -> std::same_as<SupplyResult<ContextBundle>>;
    {
        core::build_context_bundle(ctx, req, bundle_store)
    } -> std::same_as<SupplyResult<ContextBundle>>;
    { core::build_verdict(ctx, "diff") } -> std::same_as<SupplyResult<Verdict>>;
    { core::build_verdict(ctx, "diff", "file.cpp", opts) } -> std::same_as<SupplyResult<Verdict>>;
    { shared_bundle_cache() } -> std::same_as<SupplyResult<std::shared_ptr<BundleCache>>>;
    { assemble_bundle(bundle) } -> std::same_as<SupplyResult<AddressedBundle>>;
    { bundle_content_key(bundle.landing_anchors) } -> std::same_as<SupplyResult<std::string>>;
    { landing_injections(ctx) } -> std::same_as<LandingInjections>;
    {
        resolve_landing(task, injections.detector, injections.layer_rules, injections.siblings)
    } -> std::same_as<SupplyResult<std::vector<Landing>>>;
    { score_domains(ctx, "task") } -> std::same_as<std::vector<DomainScore>>;
    { latin_tokens_for_katakana("デモ") } -> std::same_as<std::vector<std::string>>;
    { rank_spec_clauses("task", bundle.spec_clauses) } -> std::same_as<std::vector<SpecClause>>;
    { rank_exemplars("task", bundle.exemplars) } -> std::same_as<std::vector<FunctionNode>>;
    { build_hotspots(ctx) } -> std::same_as<SupplyResult<std::vector<HotspotRow>>>;
    {
        compute_metrics(input.graph, membership_of(ctx))
    } -> std::same_as<SupplyResult<std::vector<NodeMetrics>>>;
    { derive_thresholds(metrics) } -> std::same_as<Thresholds>;
    { verify_thresholds(ctx) } -> std::same_as<SupplyResult<Thresholds>>;
    { rule_conformance_gate() } -> std::same_as<Gate>;
    { duplication_gate(deps) } -> std::same_as<Gate>;
    { spec_linkage_gate(true) } -> std::same_as<Gate>;
    { coupling_delta_gate() } -> std::same_as<Gate>;
    { convention_drift_gate() } -> std::same_as<Gate>;
    { plan_conformance_gate(plan, {}) } -> std::same_as<SupplyResult<GateResult>>;
    { verify(input, build_default_gates(deps)) } -> std::same_as<SupplyResult<Verdict>>;
});

static_assert(requires(const core::AnalysisContext& ctx, const ContextBundle& bundle,
                       const DiffInput& input, const Thresholds& thresholds) {
    { order_bundle_segments(bundle) } -> std::same_as<std::vector<BundleSegment>>;
    { context_domain_detector(ctx) } -> std::same_as<DomainDetector>;
    { context_sibling_lookup(ctx) } -> std::same_as<SiblingLookup>;
    { context_layer_rules(ctx) } -> std::same_as<LayerRules>;
    { pick_precedent({}) } -> std::same_as<std::optional<Sibling>>;
    { tokenize_relevance_text("task") } -> std::same_as<std::vector<std::string>>;
    { percentile({}, 0.5) } -> std::same_as<double>;
    { is_flagged(thresholds, kMetricKeys.front(), 1.0) } -> std::same_as<bool>;
    { detail::case_style("name") } -> std::same_as<detail::CaseStyle>;
    { detail::dominant({}) } -> std::same_as<std::optional<std::string>>;
    { detail::common_suffix({}) } -> std::same_as<std::optional<std::string>>;
    { detail::is_jsx_component("Name", "file.tsx") } -> std::same_as<bool>;
    { changed_anchors(input) } -> std::same_as<std::vector<AnchorId>>;
    { is_test_file_path("path") } -> std::same_as<bool>;
    { production_changed(input) } -> std::same_as<std::vector<FunctionNode>>;
    {
        select_siblings(ctx, std::nullopt, input.changed)
    } -> std::same_as<std::vector<FunctionNode>>;
});

static_assert(requires(const cli::CliArgs& args, const Plan& plan, const PlanRepo& repo,
                       const std::vector<PlanRepo>& repos,
                       const std::vector<PlanDomainCandidate>& candidates,
                       const domains::ProgramDomainConfig& layers, const UxCriticalBridgeInput& ux,
                       const DuplicateQuery& query) {
    { cli::run_plan(args) } -> std::same_as<cli::Result>;
    { cli::resolve_map_hints(args) } -> std::same_as<cli::ResolvedMapHints>;
    { cli::resolve_plan_repos(args) } -> std::same_as<Expected<std::vector<PlanRepo>, cli::Error>>;
    {
        collect_all_candidates(repos)
    } -> std::same_as<SupplyResult<std::vector<PlanDomainCandidate>>>;
    { build_plan("task", repos) } -> std::same_as<SupplyResult<Plan>>;
    { decompose_deterministically("task", repos, candidates) } -> std::same_as<Decomposition>;
    { decompose_with_llm("task", candidates) } -> std::same_as<SupplyResult<Decomposition>>;
    {
        collect_data_defs(repo, "domain", nullptr)
    } -> std::same_as<SupplyResult<std::vector<PlanDataDef>>>;
    { find_duplicates(repo, query, {}) } -> std::same_as<std::vector<PlanDuplicate>>;
    { find_exemplar(repo, "domain") } -> std::same_as<SupplyResult<std::optional<PlanExemplar>>>;
    { collect_map_hints("task", {}) } -> std::same_as<SupplyResult<PlanMapHints>>;
    { format_plan(plan) } -> std::same_as<std::string>;
    { format_plan_okf(plan) } -> std::same_as<std::string>;
    { save_plan(plan, {}) } -> std::same_as<SupplyResult<SavePlanResult>>;
    { load_plan("file") } -> std::same_as<SupplyResult<Plan>>;
    { is_public_api_name("name") } -> std::same_as<bool>;
    { build_plan_layer_warnings(plan.items, layers) } -> std::same_as<PlanLayerAnalysis>;
    { evaluate_plan_conformance(plan, {}) } -> std::same_as<SupplyResult<PlanConformance>>;
    {
        resolve_ux_critical_domain_names(ux)
    } -> std::same_as<SupplyResult<std::vector<std::string>>>;
});

static_assert(requires(const PlanRepo& repo, const PlanItem& item,
                       const domains::ProgramDomainConfig& layers,
                       const std::vector<PlanDomainCandidate>& candidates) {
    { repo_relative(repo.repo_path, "file.cpp") } -> std::same_as<std::string>;
    { collect_candidates(repo) } -> std::same_as<SupplyResult<std::vector<PlanDomainCandidate>>>;
    { matches_planned_path("path", "path") } -> std::same_as<bool>;
    { domain_files(repo, "domain", nullptr) } -> std::same_as<lapilli::OrderedSet<std::string>>;
    { build_decompose_prompt("task", candidates) } -> std::same_as<std::string>;
    { parse_decomposition("answer", candidates) } -> std::same_as<SupplyResult<Decomposition>>;
    { pick_exemplar_sibling({}, std::nullopt, "task") } -> std::same_as<std::optional<Sibling>>;
    { domain_layer(repo, "domain") } -> std::same_as<std::optional<std::string>>;
    { from_hits("task", {}) } -> std::same_as<PlanMapHints>;
    { item_layer(layers, item) } -> std::same_as<std::optional<std::string>>;
    { is_accessor_name("getName") } -> std::same_as<bool>;
    { plan_hash("task", {}) } -> std::same_as<SupplyResult<std::string>>;
    { plan_file_path(repo.repo_path, "hash") } -> std::same_as<SupplyResult<std::string>>;
    { latest_plan_file(repo.repo_path) } -> std::same_as<SupplyResult<std::optional<std::string>>>;
    { knowledge_log_path_for(repo.repo_path, repo.id) } -> std::same_as<std::string>;
    { has_knowledge_log(repo.repo_path, repo.id) } -> std::same_as<SupplyResult<bool>>;
});

constexpr auto kEmbeddingDiagnostic =
    "duplication dependencies preserve the provider error and its full diagnostic";
LAPILLI_TEST(kEmbeddingDiagnostic) {
    providers::Providers clients;
    clients.embed = [](std::span<const std::string> texts)
        -> providers::ProviderResult<std::vector<std::vector<double>>> {
        return Unexpected(providers::ProviderFailure{.code = providers::ProviderError::Embedding,
                                                     .message = texts.front()});
    };
    const DuplicationDeps dependencies{.embed = clients.embed,
                                       .similarity_threshold = std::nullopt};
    const std::vector<std::string> texts{std::string{"埋め込み失敗"} + '\0' + "model-id"};
    const auto result = dependencies.embed(texts);
    LAPILLI_CHECK(!result);
    LAPILLI_CHECK(result.error().code == providers::ProviderError::Embedding);
    LAPILLI_CHECK_EQ(result.error().message, texts.front());
}

constexpr auto kBlockingVerdict =
    "a blocking verdict and a computation error remain distinguishable";
LAPILLI_TEST(kBlockingVerdict) {
    Verdict blocked;
    auto& result = blocked.gates.emplace_back();
    result.gate = GateResult::Gate::Duplication;
    result.anchors.push_back({"original"});
    const SupplyResult<Verdict> decision = blocked;
    blocked.gates.clear();
    LAPILLI_CHECK(decision && !decision->pass);
    LAPILLI_CHECK_EQ(decision->gates.at(0).anchors.at(0).value, "original");
    const SupplyResult<Verdict> failed =
        Unexpected(SupplyFailure{.code = SupplyError::Embedding, .message = "diagnostic"});
    LAPILLI_CHECK(!failed);
    LAPILLI_CHECK(failed.error().code == SupplyError::Embedding);
    LAPILLI_CHECK_EQ(failed.error().message, "diagnostic");
}

constexpr auto kPlanCopy = "plan dependency ids and missing exemplars survive copying";
LAPILLI_TEST(kPlanCopy) {
    Plan plan;
    plan.items.emplace_back().id = "repo/search";
    auto& second = plan.items.emplace_back();
    second.id = "repo/search#2";
    second.depends_on.push_back(plan.items.front().id);
    const auto copy = plan;
    plan.items.clear();
    LAPILLI_CHECK_EQ(copy.kVersion, "plan-v2");
    LAPILLI_CHECK_EQ(copy.items.at(1).depends_on.at(0), "repo/search");
    LAPILLI_CHECK(!copy.items.at(1).exemplar);
    LAPILLI_CHECK(!copy.stored_for_repo);
}

constexpr auto kMembershipAndThresholds =
    "membership replacement keeps insertion order and threshold slots follow metric keys";
LAPILLI_TEST(kMembershipAndThresholds) {
    DomainMembership membership;
    membership.set("z", {AnchorId{"a"}});
    membership.set("a", {});
    membership.set("z", {AnchorId{"b"}});
    LAPILLI_CHECK_EQ(membership.size(), 2U);
    LAPILLI_CHECK_EQ(membership.begin()->first, "z");
    LAPILLI_CHECK_EQ(membership.begin()->second.at(0).value, "b");
    Thresholds thresholds{};
    LAPILLI_CHECK_EQ(thresholds.size(), 7U);
    for (std::size_t i = 0; i < thresholds.size(); ++i) {
        LAPILLI_CHECK_EQ(static_cast<std::size_t>(kMetricKeys.at(i)), i);
    }
}

} // namespace anatomia::supply
