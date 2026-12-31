#include "knowledge/domain/relation_types.hpp"

#include <algorithm>
namespace anatomia::knowledge {
bool is_domain_relation_kind(const Json& value) noexcept {
    if (!value.is_string()) return false;
    return std::ranges::find(kDomainRelationKinds, value.get_ref<const std::string&>()) !=
           kDomainRelationKinds.end();
}
std::string domain_relation_edge_id(const DomainRelationEndpoints& relation) {
    return "domain-relates-domain:" + relation.from_domain_id + "->" + relation.to_domain_id;
}
} // namespace anatomia::knowledge
