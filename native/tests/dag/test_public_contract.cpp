// Domain: static-anatomy
#include "dag/context_labels.hpp"
#include "dag/diff.hpp"
#include "dag/extract.hpp"
#include "dag/freeze.hpp"
#include "dag/measure.hpp"
#include "dag/normalize.hpp"
#include "dag/script_types.hpp"
#include "domains/discovery/investigate_orphans.hpp"
#include "domains/focused_testing/focused_testing.hpp"
#include "domains/retune/error.hpp"
#include "domains/retune/gather.hpp"
#include "domains/retune/graph_stats.hpp"
#include "domains/retune/grouping.hpp"
#include "domains/retune/llm.hpp"
#include "domains/retune/load_taxonomy.hpp"
#include "domains/retune/pipeline.hpp"
#include "domains/retune/prompts.hpp"
#include "domains/retune/register.hpp"
#include "domains/retune/screens.hpp"
#include "domains/retune/state.hpp"
#include "domains/retune/steps.hpp"
#include "domains/retune/taxonomy_ops.hpp"
#include "domains/retune/taxonomy_store.hpp"
#include "domains/retune/types.hpp"
#include "domains/retune/validation.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace anatomia {
namespace {

// Check function types without taking addresses or linking future implementations.
static_assert(std::same_as<decltype(dag::argument_labels),
                           std::vector<std::string>(std::span<const AstNode* const>, std::size_t)>);
static_assert(
    std::same_as<decltype(dag::diff_files), dag::DiffResult(const FileNode&, const FileNode&)>);
static_assert(std::same_as<decltype(dag::DiffResult::changed),
                           std::vector<std::pair<FunctionNode, FunctionNode>>>);
static_assert(std::same_as<decltype(dag::extract_functions),
                           std::vector<FunctionNode>(const dag::Tree&, std::string_view)>);
static_assert(
    std::same_as<decltype(dag::freeze_body), decltype(FunctionNode::body_ast)(const AstNode&)>);
static_assert(std::same_as<decltype(dag::pick_function),
                           const FunctionNode*(std::span<const FunctionNode>,
                                               std::optional<std::string_view>, std::size_t)>);
static_assert(std::same_as<decltype(dag::normalize), std::string(const AstNode&)>);
static_assert(std::same_as<decltype(dag::accessor_kind),
                           std::optional<FunctionNode::Accessor>(const AstNode&)>);

// These public declarations must compose without definitions from core, modules or screens.
namespace discovery = domains::discovery;
namespace focus = domains::focused_testing;
static_assert(std::same_as<decltype(discovery::OrphanInvestigationOptions::granularity),
                           std::optional<modules::ModuleGranularity>>);
static_assert(
    std::same_as<decltype(discovery::investigate_orphan_functions),
                 Expected<discovery::OrphanInvestigation, discovery::DiscoveryDiagnostic>(
                     const core::AnalysisContext&, const discovery::OrphanInvestigationOptions&)>);
static_assert(
    std::same_as<decltype(focus::build_focused_testing_facts),
                 Expected<focus::FocusedTestingFacts, focus::FocusedTestingDiagnostic>(
                     const core::AnalysisContext&, std::span<const focus::DomainFocusPolicy>)>);

} // namespace
} // namespace anatomia

namespace anatomia::domains::retune {
namespace {

template <class T>
using Result = Expected<T, RetuneDiagnostic>;

static_assert(std::same_as<decltype(to_string), std::string_view(RetuneError) noexcept>);
static_assert(
    std::same_as<decltype(gather_spec_headings), std::vector<std::string>(std::string_view)>);
static_assert(
    std::same_as<decltype(classify_by_size), SizeSplit(std::span<const NodeSummary>, double)>);
static_assert(std::same_as<decltype(domain_plan_to_def), Result<DomainDef>(const DomainPlan&)>);
static_assert(std::same_as<
              LLMClient, std::function<Expected<std::string, DomainDiagnostic>(std::string_view)>>);
static_assert(std::same_as<decltype(call_llm_json),
                           Result<Json>(const LLMClient&, std::string_view) noexcept>);
static_assert(std::same_as<decltype(load_taxonomy_resolver),
                           std::optional<ModuleResolver>(std::string_view) noexcept>);
static_assert(std::same_as<decltype(run_retune_on_context),
                           Result<RetuneReport>(const core::AnalysisContext&, std::string_view,
                                                const LLMClient&, const RetuneOptions&,
                                                const DomainReviewSummary*)>);
static_assert(std::same_as<decltype(step2_prompt),
                           std::string(std::span<const DomainSkeleton>, std::span<const DirStat>)>);
static_assert(std::same_as<decltype(register_taxonomy),
                           Result<RegisterResult>(std::string_view, const Taxonomy&)>);
static_assert(
    std::same_as<decltype(ScreenPlan::graph), std::shared_ptr<const screens::ScreenGraph>>);
static_assert(
    std::same_as<decltype(detect_screen_plan), Result<ScreenPlan>(const core::AnalysisContext&)>);
static_assert(std::same_as<decltype(record_pass), RetuneState(const RetuneState&, const Taxonomy&,
                                                              std::optional<std::string_view>)>);
static_assert(
    std::same_as<decltype(step5_split),
                 Result<StepLog>(const LLMClient&, Taxonomy&, double, const DomainReviewSummary*)>);
static_assert(std::same_as<decltype(find_module),
                           std::optional<ModuleMatchView>(Taxonomy&, std::string_view)>);
static_assert(
    std::same_as<decltype(load_taxonomy),
                 Result<std::optional<Taxonomy>>(std::string_view, std::string_view) noexcept>);
static_assert(
    std::same_as<decltype(assert_taxonomy_domain_names), Result<std::monostate>(const Taxonomy&)>);
static_assert(Taxonomy::kVersion == 1 && RetuneState::kVersion == 1);
static_assert(std::same_as<decltype(ModulePlan::names), std::optional<std::vector<std::string>>>);
static_assert(std::same_as<decltype(DomainReviewDomainStat::cohesion), std::optional<double>>);
static_assert(std::same_as<decltype(DomainReviewSummary::boundary_drift),
                           std::vector<DomainReviewDriftFinding>>);
static_assert(
    std::same_as<decltype(DomainReviewSummary::overlap), std::vector<DomainReviewOverlapFinding>>);

constexpr auto kModuleViews = "module views borrow the plan while reports own their filters";
LAPILLI_TEST(kModuleViews) {
    RetuneReport report;
    auto& domain = report.taxonomy.domains.emplace_back();
    auto& module = domain.modules.emplace_back();
    const ModuleMatchView view{domain, module};
    LAPILLI_CHECK_EQ(&view.domain, &domain);
    LAPILLI_CHECK_EQ(&view.module, &module);
    LAPILLI_CHECK(!module.names.has_value());
    view.module.names.emplace();
    const auto snapshot = report;
    view.module.names->push_back("render");
    LAPILLI_CHECK_EQ(module.names->size(), 1U);
    const auto& names = snapshot.taxonomy.domains.at(0).modules.at(0).names;
    LAPILLI_CHECK(names.has_value() && names->empty());
}

} // namespace
} // namespace anatomia::domains::retune
