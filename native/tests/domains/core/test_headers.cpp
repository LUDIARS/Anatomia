// Domain: domain-modeling
#include "core/analyze.hpp"
#include "core/verdict.hpp"
#include "domains/core/assignment.hpp"
#include "domains/core/cache.hpp"
#include "domains/core/card.hpp"
#include "domains/core/compile.hpp"
#include "domains/core/regex_source.hpp"
#include "domains/core/spec_links.hpp"
#include "domains/core/warnings.hpp"
#include "dynamic/record/ingest.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace anatomia::domains {
namespace {

static_assert(std::same_as<decltype(core::VerifyOptions::card_cache), CardCache*>);
static_assert(std::same_as<decltype(core::AnalysisContext::domains),
                           std::optional<std::vector<DetectionResult>>>);
static_assert(requires(const DomainOntology& ontology, const core::AnalysisContext& context,
                       const graph::CodeGraphQuery& graph, const LLMClient& llm,
                       const DetectionResult& result, const DomainHealthInput& input) {
    {
        assert_domain_definition_name(result.domain)
    } noexcept -> std::same_as<Expected<std::monostate, DomainDiagnostic>>;
    { hash_ontology(ontology) } -> std::same_as<Expected<std::string, DomainError>>;
    {
        compile_domain_rules(ontology)
    } -> std::same_as<Expected<std::vector<Rule>, DomainDiagnostic>>;
    { create_card_cache() } -> std::same_as<std::shared_ptr<CardCache>>;
    { dynamic::cards_from_domains(input.domains) } -> std::same_as<std::vector<DomainCard>>;
    {
        generate_card(result.domain, result, graph, llm)
    } -> std::same_as<Expected<DomainCard, DomainDiagnostic>>;
    { invalid_regex_params(nullptr) } -> std::same_as<std::vector<InvalidRegexParam>>;
    {
        build_spec_links(context)
    } -> std::same_as<Expected<std::vector<SpecLinkRow>, DomainDiagnostic>>;
    { assess_domain_health(input) } -> std::same_as<DomainHealthSummary>;
});

constexpr auto kCard = "a card owns its key anchors while the health view borrows detections";
LAPILLI_TEST(kCard) {
    std::vector<DetectionResult> detections(1);
    auto& detected = detections.front();
    detected.domain = "storage";
    detected.implementors.push_back(AnchorId{"read"});
    const DomainHealthInput input{"repo", {}, detections};
    DomainCard card;
    card.domain = detected.domain;
    card.key_anchors = detected.implementors;
    detected.implementors.clear();
    LAPILLI_CHECK_EQ(input.domains.data(), detections.data());
    LAPILLI_CHECK(input.domains.front().implementors.empty());
    LAPILLI_CHECK_EQ(card.domain, "storage");
    LAPILLI_CHECK_EQ(card.key_anchors.at(0).value, "read");
}

} // namespace
} // namespace anatomia::domains
