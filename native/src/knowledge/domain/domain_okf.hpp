// Domain: domain-modeling
#pragma once

#include "knowledge/domain/types.hpp"
#include "knowledge/error.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::knowledge {

// Hash text as UTF-8 and preserve binary artifacts byte for byte.
[[nodiscard]] KnowledgeResult<std::string> content_hash(std::string_view content);
// Hash binary content without reinterpreting it as text.
[[nodiscard]] KnowledgeResult<std::string> content_hash(std::span<const std::byte> content);
// Render the approved definition and hierarchy for the selected service.
[[nodiscard]] KnowledgeResult<std::string> render_domain_okf(
    const ApprovedDomain& domain, std::span<const DomainHierarchyEdge> hierarchy,
    std::string_view service);
// Map a domain identity to its OKF document name.
[[nodiscard]] KnowledgeResult<std::string> domain_okf_file_name(std::string_view domain_id);

} // namespace anatomia::knowledge
