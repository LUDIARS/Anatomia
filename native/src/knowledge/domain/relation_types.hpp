// Domain: domain-modeling
#pragma once

#include "common/types.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::knowledge {

inline constexpr std::array<std::string_view, 3> kDomainRelationKinds{"depends-on", "collaborates",
                                                                      "shared-kernel"};
enum class DomainRelationKind { DependsOn, Collaborates, SharedKernel };

// Ordered business-domain pair used to identify a context-map relationship.
struct DomainRelationEndpoints {
    std::string from_domain_id;
    std::string to_domain_id;
};

// Retain the contributing program-domain dependencies behind the weight.
struct DomainRelationCandidate : DomainRelationEndpoints {
    struct Pair {
        std::string from;
        std::string to;
        double weight = 0;
    };
    double weight = 0;
    std::vector<Pair> program_domain_pairs;
};

// Draft a meaning and rationale for a candidate before human review.
struct DomainRelationProposal : DomainRelationEndpoints {
    static constexpr bool kDraft = true;
    std::string proposal_id;
    DomainRelationKind relation{};
    std::string rationale;
    DomainRelationCandidate candidate;
};

// Record the approved meaning of the relationship and its proposal origin.
struct ApprovedDomainRelation : DomainRelationEndpoints {
    DomainRelationKind relation{};
    std::string rationale;
    std::optional<std::string> proposal_id;
};

// Check that a JSON value names a recognized context-map relationship.
[[nodiscard]] bool is_domain_relation_kind(const Json& value) noexcept;
// Use a stable pair identifier so repeated approvals update the existing edge.
[[nodiscard]] std::string domain_relation_edge_id(const DomainRelationEndpoints& relation);

} // namespace anatomia::knowledge
