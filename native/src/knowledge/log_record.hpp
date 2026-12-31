#pragma once

#include "knowledge/log.hpp"

#include <array>
#include <string_view>

namespace anatomia::knowledge::detail {

// Wire order follows the enum declarations in types.hpp. This table is also the graph schema.
struct EdgeRuleView {
    std::string_view name;
    KnowledgeNodeKind from;
    KnowledgeNodeKind to;
};
inline constexpr auto kEdgeRules = std::to_array<EdgeRuleView>({
    {"subdomain-of", KnowledgeNodeKind::Domain, KnowledgeNodeKind::Domain},
    {"domain-relates-domain", KnowledgeNodeKind::Domain, KnowledgeNodeKind::Domain},
    {"domain-owns-spec", KnowledgeNodeKind::Domain, KnowledgeNodeKind::SpecClause},
    {"domain-relates-spec", KnowledgeNodeKind::Domain, KnowledgeNodeKind::SpecClause},
    {"domain-owns-code", KnowledgeNodeKind::Domain, KnowledgeNodeKind::CodeSymbol},
    {"program-domain-contains-code", KnowledgeNodeKind::ProgramDomain,
     KnowledgeNodeKind::CodeSymbol},
    {"domain-uses-code", KnowledgeNodeKind::Domain, KnowledgeNodeKind::CodeSymbol},
    {"code-relates-spec", KnowledgeNodeKind::CodeSymbol, KnowledgeNodeKind::SpecClause},
    {"scene-contains", KnowledgeNodeKind::Scene, KnowledgeNodeKind::SceneElement},
    {"subscene-of", KnowledgeNodeKind::Scene, KnowledgeNodeKind::Scene},
    {"scene-transitions-to", KnowledgeNodeKind::Scene, KnowledgeNodeKind::Scene},
    {"scene-has-entry", KnowledgeNodeKind::Scene, KnowledgeNodeKind::CodeSymbol},
    {"scene-activates-code", KnowledgeNodeKind::Scene, KnowledgeNodeKind::CodeSymbol},
    {"scene-activates-domain", KnowledgeNodeKind::Scene, KnowledgeNodeKind::Domain},
    {"scene-relates-spec", KnowledgeNodeKind::Scene, KnowledgeNodeKind::SpecClause},
    {"scene-element-realized-by", KnowledgeNodeKind::SceneElement, KnowledgeNodeKind::CodeSymbol},
    {"entry-point-has-symbol", KnowledgeNodeKind::EntryPoint, KnowledgeNodeKind::CodeSymbol},
    {"entry-point-activates-domain", KnowledgeNodeKind::EntryPoint, KnowledgeNodeKind::Domain},
});

// Serialize the caller's part of a transaction in the key order of the Node literals.
[[nodiscard]] Json draft_record(const KnowledgeTransactionDraft& draft);
// Serialize a transaction, omitting the digest only while materializing a draft.
[[nodiscard]] Json transaction_record(const KnowledgeTransaction& transaction);
// Map a verified wire record to an owning transaction.
[[nodiscard]] KnowledgeResult<KnowledgeTransaction> read_transaction(const Json& record);
// Apply all operations before validating the resulting graph.
[[nodiscard]] KnowledgeStatus apply_transaction(KnowledgeGraph& graph,
                                                const KnowledgeTransaction& transaction);

} // namespace anatomia::knowledge::detail
