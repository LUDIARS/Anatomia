// Domain: delivery-surface
// @spec domain.map.read
#pragma once

#include "knowledge/types.hpp"
#include "project/analysis_desk.hpp"
#include "service/entrance.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::service {

// One page of the approved domains in the order of their ids.
struct DomainPage {
    struct Domain {
        std::string id;
        std::string name;
        std::string purpose;
        std::vector<std::string> owned_code_symbol_ids;
    };
    std::vector<Domain> domains;
    // The cursor of the next page.
    std::optional<std::string> next;
    std::size_t total = 0;
};

// Null when `after` names no approved domain.
[[nodiscard]] std::optional<DomainPage> read_domain_page(const knowledge::KnowledgeGraph& state,
                                                         const std::optional<std::string>& after,
                                                         std::size_t limit);
// The operation `domain.map.read`. The desk must outlive its jobs.
[[nodiscard]] Offer offer_domain_map(project::AnalysisDesk& desk);

} // namespace anatomia::service
