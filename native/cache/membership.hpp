#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {
struct MembershipFilter {
    std::string directory_suffix, exact_path, exact_name;
};
struct Membership {
    std::string domain;
    std::vector<MembershipFilter> filters;
    bool owns(std::string_view relative, std::string_view absolute, std::string_view name) const;
};

// Only declarative membership domains, never policies or executable plugins.
std::optional<Membership> parse_membership(std::string_view json);
bool safe_relative(std::string_view path);
}
