// Domain: domain-modeling
#include "domains/core/detect.hpp"
#include "domains/core/engine.hpp"
#include "domains/core/error.hpp"
#include "domains/core/matcher.hpp"
#include "domains/core/ontology.hpp"
#include "domains/core/predicate.hpp"
#include "domains/core/presets.hpp"
#include "domains/core/template.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace anatomia::domains {
namespace {

static_assert(std::same_as<BuiltinSelection, std::variant<BuiltinMode, std::vector<std::string>>>);
static_assert(kDefaultBuiltinSelection == BuiltinMode::None);

// Exercise calls that omit options without requiring the implementation targets.
static_assert(requires(const DomainDef& def, const DomainOntology& ontology,
                       const graph::CodeGraphQuery& graph, std::span<const FunctionNode> functions,
                       const CodeNode& node, const NodeFilter& filter, const TemplateRule& rule,
                       const FunctionNode& function, std::span<const CodeNode> nodes) {
    { load_ontology() } noexcept -> std::same_as<Expected<DomainOntology, DomainDiagnostic>>;
    { no_cycle() } -> std::same_as<Predicate>;
    {
        evaluate_predicate(no_cycle(), graph)
    } -> std::same_as<Expected<std::vector<Violation>, DomainDiagnostic>>;
    { matches_filter(node, filter) } -> std::same_as<Expected<bool, DomainDiagnostic>>;
    {
        select_nodes(nodes, filter)
    } -> std::same_as<Expected<std::vector<CodeNode>, DomainDiagnostic>>;
    {
        match_template(rule, function)
    } -> std::same_as<Expected<std::optional<MatchResult>, DomainDiagnostic>>;
    {
        detect_domain(def, graph, functions)
    } -> std::same_as<Expected<DetectionResult, DomainDiagnostic>>;
    {
        detect_domains(ontology, graph, functions)
    } -> std::same_as<Expected<std::vector<DetectionResult>, DomainDiagnostic>>;
});

constexpr auto kSnapshot = "a detection snapshot retains legacy ownership and policy evidence";
LAPILLI_TEST(kSnapshot) {
    DetectionPartition current;
    auto& legacy = current.domains.emplace_back();
    legacy.domain = "storage";
    legacy.implementors.push_back(AnchorId{"open"});
    auto& policy = current.policy_results.emplace_back();
    policy.role = DomainRole::Policy;
    policy.violations.emplace_back().anchors = legacy.implementors;

    const auto snapshot = current;
    legacy.role = DomainRole::Semantic;
    legacy.implementors.clear();
    policy.violations.clear();
    const auto& owner = snapshot.domains.at(0);
    const auto& result = snapshot.policy_results.at(0);
    LAPILLI_CHECK(!owner.role.has_value());
    LAPILLI_CHECK_EQ(owner.domain, "storage");
    LAPILLI_CHECK_EQ(owner.implementors.at(0).value, "open");
    LAPILLI_CHECK(result.role == DomainRole::Policy);
    LAPILLI_CHECK_EQ(result.violations.at(0).anchors, owner.implementors);
}

} // namespace
} // namespace anatomia::domains
