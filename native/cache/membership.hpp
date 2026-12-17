#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {
struct MembershipFilter {
    std::string directory_suffix, exact_path, exact_name;
    bool recursive=false;
};
struct Membership {
    std::string domain;
    std::vector<MembershipFilter> filters;
    // No decision if a recursive match depends on the checkout location.
    std::optional<bool> owns(std::string_view relative, std::string_view absolute, std::string_view name) const;
};

// Only declarative membership domains, never policies or executable plugins.
std::optional<Membership> parse_membership(std::string_view json);
bool safe_relative(std::string_view path);
}
