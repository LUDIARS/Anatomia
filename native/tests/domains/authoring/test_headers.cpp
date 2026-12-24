// Domain: domain-modeling
#include "domains/authoring/draft.hpp"
#include "domains/authoring/error.hpp"
#include "domains/authoring/reconcile.hpp"
#include "domains/authoring/store.hpp"
#include "domains/authoring/types.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <string>
#include <variant>

namespace anatomia::domains {

static_assert(std::same_as<decltype(parse_drafts("")), AuthoringResult<std::vector<DomainDraft>>>);
static_assert(noexcept(load_editable_domains("")));
static_assert(std::same_as<decltype(reconcile_drafts({}, {})), AuthoringResult<ReconcileResult>>);

constexpr auto kFieldLocks =
    "authoring retains an explicit all-fields lock and an empty override independently";
LAPILLI_TEST(kFieldLocks) {
    EditableDomainDef domain;
    LAPILLI_CHECK(!domain.locked_fields.has_value());
    domain.locked_fields.emplace().emplace_back(AllFields{});
    const auto copy = domain;
    domain.locked_fields->clear();
    LAPILLI_CHECK(domain.locked_fields.has_value());
    LAPILLI_CHECK(domain.locked_fields->empty());
    LAPILLI_CHECK(std::holds_alternative<AllFields>(copy.locked_fields->at(0)));
    LAPILLI_CHECK_EQ(kLockableFields.size(), 5U);
    LAPILLI_CHECK(!ReconcileOptions{}.force);
    LAPILLI_CHECK(!LoadEditableDomainsOptions{}.skip_invalid);
}

} // namespace anatomia::domains
