#include "web/ux_critical_policies.hpp"

#include "frameworks/scan_text.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <set>
#include <utility>

namespace anatomia::web {
using domains::focused_testing::DomainFocusPolicy;
using domains::focused_testing::FocusPriority;

UxCriticalPolicies with_ux_critical_policies(
    std::optional<std::vector<DomainFocusPolicy>> requested,
    std::span<const std::string> ux_critical_domains, std::span<const std::string> analyzed) {
    std::set<std::string, lapilli::text::JsLess> mandatory;
    for (const auto& name : ux_critical_domains)
        if (std::ranges::find(analyzed, name) != analyzed.end()) mandatory.insert(name);
    UxCriticalPolicies result;
    result.policies = std::move(requested);
    if (mandatory.empty()) return result;
    auto& policies = result.policies ? *result.policies : result.policies.emplace();
    for (const auto& name : mandatory) {
        const auto existing = std::ranges::find(policies, name, &DomainFocusPolicy::domain);
        if (existing == policies.end()) {
            result.added.push_back(name);
            DomainFocusPolicy added{};
            added.domain = name;
            added.priority = FocusPriority::Critical;
            policies.push_back(std::move(added));
        } else if (existing->priority != FocusPriority::Critical) {
            result.raised.push_back(name);
            existing->priority = FocusPriority::Critical;
        }
    }
    std::ranges::stable_sort(policies, [](const auto& left, const auto& right) {
        return frameworks::scan::compare(left.domain, right.domain) < 0;
    });
    return result;
}

} // namespace anatomia::web
