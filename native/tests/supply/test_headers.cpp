#include "core/bundle.hpp"
#include "core/verdict.hpp"
#include "supply/bundle.hpp"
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
#include <string>
#include <vector>

namespace anatomia::supply {

// These are unevaluated consumer calls. No business implementation is linked by the header tests.
static_assert(requires(const core::AnalysisContext& ctx, const core::BundleRequest& req,
                       const core::VerifyOptions& opts, const gates::DiffInput& input,
                       const gates::DuplicationDeps& deps, const LandingTask& task,
                       const LandingInjections& injections, const plan::Plan& plan,
                       const BundleInputs& bundle, const std::vector<NodeMetrics>& metrics) {
    { core::build_context_bundle(ctx, req) } -> std::same_as<SupplyResult<ContextBundle>>;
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
    { gates::rule_conformance_gate() } -> std::same_as<gates::Gate>;
    { gates::duplication_gate(deps) } -> std::same_as<gates::Gate>;
    { gates::spec_linkage_gate(true) } -> std::same_as<gates::Gate>;
    { gates::coupling_delta_gate() } -> std::same_as<gates::Gate>;
    { gates::convention_drift_gate() } -> std::same_as<gates::Gate>;
    { gates::plan_conformance_gate(plan, {}) } -> std::same_as<SupplyResult<GateResult>>;
    { verify(input, build_default_gates(deps)) } -> std::same_as<SupplyResult<Verdict>>;
});

static_assert(requires(const core::AnalysisContext& ctx, const ContextBundle& bundle,
                       const gates::DiffInput& input, const Thresholds& thresholds) {
    { order_bundle_segments(bundle) } -> std::same_as<std::vector<BundleSegment>>;
    { context_domain_detector(ctx) } -> std::same_as<DomainDetector>;
    { context_sibling_lookup(ctx) } -> std::same_as<SiblingLookup>;
    { context_layer_rules(ctx) } -> std::same_as<LayerRules>;
    { pick_precedent({}) } -> std::same_as<std::optional<Sibling>>;
    { tokenize_relevance_text("task") } -> std::same_as<std::vector<std::string>>;
    { percentile({}, 0.5) } -> std::same_as<double>;
    { is_flagged(thresholds, kMetricKeys.front(), 1.0) } -> std::same_as<bool>;
    { gates::detail::case_style("name") } -> std::same_as<gates::detail::CaseStyle>;
    { gates::detail::dominant({}) } -> std::same_as<std::optional<std::string>>;
    { gates::detail::common_suffix({}) } -> std::same_as<std::optional<std::string>>;
    { gates::detail::is_jsx_component("Name", "file.tsx") } -> std::same_as<bool>;
    { gates::changed_anchors(input) } -> std::same_as<std::vector<AnchorId>>;
    { gates::is_test_file_path("path") } -> std::same_as<bool>;
    { gates::production_changed(input) } -> std::same_as<std::vector<FunctionNode>>;
    {
        select_siblings(ctx, std::nullopt, input.changed)
    } -> std::same_as<std::vector<FunctionNode>>;
});

static_assert(requires(const cli::CliArgs& args, const plan::Plan& plan, const plan::PlanRepo& repo,
                       const std::vector<plan::PlanRepo>& repos,
                       const std::vector<plan::PlanDomainCandidate>& candidates,
                       const domains::program::ProgramDomainConfig& layers,
                       const plan::UxCriticalBridgeInput& ux, const plan::DuplicateQuery& query) {
    { cli::run_plan(args) } -> std::same_as<cli::Result>;
    { cli::resolve_map_hints(args) } -> std::same_as<cli::ResolvedMapHints>;
    {
        cli::resolve_plan_repos(args)
    } -> std::same_as<Expected<std::vector<plan::PlanRepo>, cli::Error>>;
    {
        plan::collect_all_candidates(repos)
    } -> std::same_as<SupplyResult<std::vector<plan::PlanDomainCandidate>>>;
    { plan::build_plan("task", repos) } -> std::same_as<SupplyResult<plan::Plan>>;
    {
        plan::decompose_deterministically("task", repos, candidates)
    } -> std::same_as<plan::Decomposition>;
    {
        plan::decompose_with_llm("task", candidates)
    } -> std::same_as<SupplyResult<plan::Decomposition>>;
    {
        plan::collect_data_defs(repo, "domain", nullptr)
    } -> std::same_as<SupplyResult<std::vector<plan::PlanDataDef>>>;
    { plan::find_duplicates(repo, query, {}) } -> std::same_as<std::vector<plan::PlanDuplicate>>;
    {
        plan::find_exemplar(repo, "domain")
    } -> std::same_as<SupplyResult<std::optional<plan::PlanExemplar>>>;
    { plan::collect_map_hints("task", {}) } -> std::same_as<SupplyResult<plan::PlanMapHints>>;
    { plan::format_plan(plan) } -> std::same_as<std::string>;
    { plan::format_plan_okf(plan) } -> std::same_as<std::string>;
    { plan::save_plan(plan, {}) } -> std::same_as<SupplyResult<plan::SavePlanResult>>;
    { plan::load_plan("file") } -> std::same_as<SupplyResult<plan::Plan>>;
    { plan::is_public_api_name("name") } -> std::same_as<bool>;
    {
        plan::build_plan_layer_warnings(plan.items, layers)
    } -> std::same_as<plan::PlanLayerAnalysis>;
    {
        plan::evaluate_plan_conformance(plan, {})
    } -> std::same_as<SupplyResult<plan::PlanConformance>>;
    {
        plan::resolve_ux_critical_domain_names(ux)
    } -> std::same_as<SupplyResult<std::vector<std::string>>>;
});

static_assert(requires(const plan::PlanRepo& repo, const plan::PlanItem& item,
                       const domains::program::ProgramDomainConfig& layers,
                       const std::vector<plan::PlanDomainCandidate>& candidates) {
    { plan::repo_relative(repo.repo_path, "file.cpp") } -> std::same_as<std::string>;
    {
        plan::collect_candidates(repo)
    } -> std::same_as<SupplyResult<std::vector<plan::PlanDomainCandidate>>>;
    { plan::matches_planned_path("path", "path") } -> std::same_as<bool>;
    {
        plan::domain_files(repo, "domain", nullptr)
    } -> std::same_as<lapilli::OrderedSet<std::string>>;
    { plan::build_decompose_prompt("task", candidates) } -> std::same_as<std::string>;
    {
        plan::parse_decomposition("answer", candidates)
    } -> std::same_as<SupplyResult<plan::Decomposition>>;
    {
        plan::pick_exemplar_sibling({}, std::nullopt, "task")
    } -> std::same_as<std::optional<Sibling>>;
    { plan::domain_layer(repo, "domain") } -> std::same_as<std::optional<std::string>>;
    { plan::from_hits("task", {}) } -> std::same_as<plan::PlanMapHints>;
    { plan::item_layer(layers, item) } -> std::same_as<std::optional<std::string>>;
    { plan::is_accessor_name("getName") } -> std::same_as<bool>;
    { plan::plan_hash("task", {}) } -> std::same_as<SupplyResult<std::string>>;
    { plan::plan_file_path(repo.repo_path, "hash") } -> std::same_as<SupplyResult<std::string>>;
    {
        plan::latest_plan_file(repo.repo_path)
    } -> std::same_as<SupplyResult<std::optional<std::string>>>;
    { plan::knowledge_log_path_for(repo.repo_path, repo.id) } -> std::same_as<std::string>;
    { plan::has_knowledge_log(repo.repo_path, repo.id) } -> std::same_as<SupplyResult<bool>>;
});

LAPILLI_TEST("a blocking verdict and a computation error remain distinguishable") {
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
    LAPILLI_CHECK_EQ(failed.error().message, "diagnostic");
}

LAPILLI_TEST("plan dependency ids and missing exemplars survive copying") {
    plan::Plan plan;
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

LAPILLI_TEST(
    "membership replacement keeps insertion order and threshold slots follow metric keys") {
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
