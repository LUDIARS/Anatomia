#include "domains/retune/pipeline.hpp"

#include "core/analyze.hpp"
#include "domains/retune/gather.hpp"
#include "domains/retune/graph_stats.hpp"
#include "domains/retune/grouping.hpp"
#include "domains/retune/register.hpp"
#include "domains/retune/screens.hpp"
#include "domains/retune/state.hpp"
#include "domains/retune/steps.hpp"
#include "screens/types.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>
#include <lapilli/ordered.hpp>

#include <algorithm>
#include <cstddef>
#include <set>
#include <utility>

namespace anatomia::domains::retune {
namespace {
constexpr std::size_t kUnassignedSample = 20;

// A failed step carries its diagnostic to the caller of the pass, like a rejected promise.
struct StepFailure {
    RetuneDiagnostic diagnostic;
};
template <class T>
T unwrap(Expected<T, RetuneDiagnostic> result) {
    if (!result) throw StepFailure{std::move(result.error())};
    return std::move(*result);
}

// Directories split by whether they hold at least one large node, in dir_stats order.
struct Directories {
    std::vector<DirStat> all;
    std::vector<DirStat> heavy;
    std::vector<DirStat> small_only;
};
Directories partition_directories(std::span<const NodeSummary> nodes, double fraction) {
    const auto split = classify_by_size(nodes, fraction);
    std::set<std::string> large;
    for (const auto& node : split.large) large.insert(node.dir);
    Directories result{.all = dir_stats(nodes), .heavy = {}, .small_only = {}};
    for (const auto& dir : result.all)
        (large.contains(dir.dir) ? result.heavy : result.small_only).push_back(dir);
    return result;
}

// Small-only directories first, then the heavy ones no assignment covered. A repeated directory
// keeps its first position.
std::vector<DirStat> merge_leftovers(const Directories& dirs, std::span<const DirStat> unresolved) {
    lapilli::OrderedMap<std::string, DirStat> by_dir;
    for (const auto& dir : dirs.small_only) by_dir.set(dir.dir, dir);
    for (const auto& dir : unresolved) by_dir.set(dir.dir, dir);
    std::vector<DirStat> result;
    for (const auto& [name, dir] : by_dir) result.push_back(dir);
    return result;
}

// The decisions of steps 1 to 8 before anything is written.
struct Decisions {
    Taxonomy taxonomy;
    std::vector<StepLog> steps;
    std::vector<std::string> low_confidence;
    ScreenPlan screens;
};

void project_screens(Decisions& decisions) {
    auto& plan = decisions.screens.plan;
    if (!plan) return;
    const auto& summary = decisions.screens.graph->summary;
    decisions.steps.push_back({.step = 8,
                               .title = "画面構成を自動検出し互換ドメインへ投影",
                               .llm = false,
                               .summary = std::to_string(summary.total) + " screens, " +
                                          std::to_string(plan->modules.size()) +
                                          " screen modules, " + std::to_string(summary.edges) +
                                          " edges",
                               .notes = {}});
    decisions.taxonomy.domains.push_back(*plan);
}

void record_unassigned(Taxonomy& taxonomy, std::span<const NodeSummary> nodes) {
    const auto missing = unwrap(unassigned_nodes(taxonomy, nodes));
    Taxonomy::Unassigned result{missing.size(), {}};
    for (std::size_t i = 0; i < std::min(kUnassignedSample, missing.size()); ++i)
        result.sample.push_back(missing[i].rel_path + ":" + missing[i].name);
    taxonomy.unassigned = std::move(result);
}

Decisions decide(const core::AnalysisContext& ctx, std::string_view project, const LLMClient& llm,
                 const RetuneOptions& options, const DomainReviewSummary* review) {
    const auto nodes = unwrap(summarize_nodes(ctx));
    const auto dirs =
        partition_directories(nodes, options.large_percentile.value_or(kDefaultLargePercentile));
    const auto purpose = gather_purpose(ctx.repo_path);
    const auto headings = gather_spec_headings(ctx.repo_path);
    Decisions result;
    result.screens = unwrap(detect_screen_plan(ctx));
    auto domains = unwrap(step1_domains(llm, project, purpose, headings, dirs.all,
                                        summarize_screens(*result.screens.graph)));
    result.steps.push_back(std::move(domains.log));
    auto assigned = unwrap(step2_assign(llm, domains.skeleton, dirs.heavy));
    result.steps.push_back(std::move(assigned.log));
    auto assembled =
        assemble_from_assignments(project, domains.skeleton, assigned.assignments, dirs.heavy);
    result.taxonomy = std::move(assembled.taxonomy);
    result.low_confidence = std::move(assembled.low_confidence);
    auto grouped =
        unwrap(step3_group(llm, domains.skeleton, merge_leftovers(dirs, assembled.leftovers)));
    static_cast<void>(apply_groups(result.taxonomy, grouped.groups));
    result.steps.push_back(std::move(grouped.log));
    result.steps.push_back(unwrap(
        step5_split(llm, result.taxonomy,
                    options.max_modules_per_domain.value_or(max_modules_per_domain()), review)));
    result.steps.push_back(
        unwrap(step6_merge(llm, result.taxonomy, nodes,
                           options.min_nodes_per_module.value_or(min_nodes_per_module()), review)));
    project_screens(result);
    record_unassigned(result.taxonomy, nodes);
    return result;
}

std::vector<std::string> review_notes(const RetuneReport& report,
                                      std::span<const std::string> low_confidence,
                                      const DomainReviewSummary* review) {
    std::vector<std::string> notes;
    const auto add_list = [&notes](std::string title, std::span<const std::string> items) {
        notes.push_back(std::move(title));
        for (const auto& item : items) notes.push_back("  - " + item);
    };
    if (report.halt_for_human)
        notes.push_back("反復 " + std::to_string(report.iteration) +
                        " 回に到達（上限 RETUNE_HALT_AFTER）。自動反復を停止し人間判断を仰ぐ（step "
                        "7）。");
    if (!low_confidence.empty())
        add_list("低確信の割当 " + std::to_string(low_confidence.size()) + " 件:", low_confidence);
    const auto& unassigned = *report.taxonomy.unassigned;
    if (unassigned.count > 0)
        add_list("未割当ノード " + std::to_string(unassigned.count) + " 件（先頭 " +
                     std::to_string(kUnassignedSample) + "）:",
                 unassigned.sample);
    if (review) {
        const auto feedback = review_feedback_notes(*review);
        notes.insert(notes.end(), feedback.begin(), feedback.end());
    }
    return notes;
}
} // namespace

// Steps 1 to 6 and 8 decide, step 4 registers and step 7 gates the next automatic pass.
Expected<RetuneReport, RetuneDiagnostic> run_retune_on_context(const core::AnalysisContext& ctx,
                                                               std::string_view project,
                                                               const LLMClient& llm,
                                                               const RetuneOptions& options,
                                                               const DomainReviewSummary* review) {
    try {
        auto decisions = decide(ctx, project, llm, options, review);
        RetuneReport report;
        report.project = project;
        report.taxonomy = std::move(decisions.taxonomy);
        report.steps = std::move(decisions.steps);
        const auto prior = load_state(ctx.repo_path, project);
        report.taxonomy.iterations = prior.iterations + 1;
        auto registered = unwrap(register_taxonomy(ctx.repo_path, report.taxonomy));
        report.written = std::move(registered.written);
        report.ontology_dir = std::move(registered.ontology_dir);
        const auto& graph = *decisions.screens.graph;
        if (graph.summary.total > 0)
            report.written.push_back(unwrap(persist_screen_graph(ctx.repo_path, project, graph)));
        const auto next = record_pass(prior, report.taxonomy, options.now);
        static_cast<void>(unwrap(save_state(ctx.repo_path, next)));
        report.iteration = next.iterations;
        report.halt_for_human = should_halt_for_human(next);
        report.human_review_notes = review_notes(report, decisions.low_confidence, review);
        return report;
    } catch (const StepFailure& failure) {
        return Unexpected{failure.diagnostic};
    }
}

Expected<RetuneReport, RetuneDiagnostic> run_retune(std::string_view repo_path,
                                                    std::string_view project, const LLMClient& llm,
                                                    const RetuneOptions& options) {
    core::AnalyzeOptions quiet;
    quiet.quiet = true;
    const auto ctx = core::analyze(repo_path, quiet);
    if (!ctx) return Unexpected{RetuneDiagnostic{RetuneError::Analysis, ctx.error().message}};
    return run_retune_on_context(*ctx, project, llm, options);
}

// Keep all low-cohesion findings but limit the drift sample, retaining its full count.
std::vector<std::string> review_feedback_notes(const DomainReviewSummary& review) {
    constexpr double kLowCohesion = 0.5;
    std::vector<std::string> notes;
    for (const auto& domain : review.domains) {
        if (domain.cohesion && domain.cohesion.value() < kLowCohesion) {
            notes.push_back("  - " + domain.domain + " (cohesion " +
                            lapilli::js_math::js_to_fixed(*domain.cohesion, 2) + ", internal " +
                            std::to_string(domain.internal_edges) + " / boundary " +
                            std::to_string(domain.boundary_edges) + ")");
        }
    }
    if (!notes.empty()) {
        notes.insert(notes.begin(), "低凝集ドメイン " + std::to_string(notes.size()) +
                                        " 件 (cohesion < " +
                                        lapilli::json::number_to_js_string(kLowCohesion) + "):");
    }
    if (!review.boundary_drift.empty()) {
        constexpr std::size_t kSampleLimit = 20;
        notes.push_back("境界ズレ疑い " + std::to_string(review.boundary_drift.size()) +
                        " 件（先頭 " + std::to_string(kSampleLimit) + "）:");
        const auto limit = std::min(kSampleLimit, review.boundary_drift.size());
        for (std::size_t i = 0; i < limit; ++i) {
            const auto& finding = review.boundary_drift[i];
            notes.push_back("  - " + finding.name + " (" + finding.file + ":" +
                            std::to_string(finding.line) + ") " + finding.domain + " → " +
                            finding.suggested);
        }
    }
    return notes;
}

} // namespace anatomia::domains::retune
