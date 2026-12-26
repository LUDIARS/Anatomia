#include "domains/core/assignment.hpp"

#include "common/js/text.hpp"

#include <lapilli/text.hpp>
namespace anatomia::domains {
bool is_reserved_domain_name(std::string_view name) {
    const auto lowered = js::to_lower(lapilli::text::js_trim(name));
    return lowered && *lowered == kUnassignedDomain;
}
Expected<std::monostate, DomainDiagnostic> assert_domain_definition_name(
    std::string_view name) noexcept {
    if (is_reserved_domain_name(name))
        return Unexpected(DomainDiagnostic{
            DomainError::ReservedName,
            "domain name \"" + std::string(name) +
                "\" is reserved for the unassigned relation state and cannot be a DomainDef"});
    return std::monostate{};
}
} // namespace anatomia::domains
