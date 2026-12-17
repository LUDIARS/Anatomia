#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {
struct MembershipFilter {
    enum class Form { child, subtree, exact, root_child, root_mjs, any_stem, named_stem };
    Form form=Form::child;
    std::string path, exact_name, first, second;
};
struct Membership {
    std::string domain;
    std::vector<MembershipFilter> filters;
    // No decision if a match depends on the checkout location.
    std::optional<bool> owns(std::string_view relative, std::string_view absolute, std::string_view name) const;
};

// Only declarative membership domains, never policies or executable plugins.
std::optional<Membership> parse_membership(std::string_view json);
bool safe_relative(std::string_view path);
}
