#pragma once

#include "web_cache/types.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::web_cache {

// One occurrence of a function in a domain.
struct DomainFunction {
    std::string anchor;
    std::string name;
    std::string path;
    std::size_t line = 0;
    std::optional<std::string> comment;
    std::vector<std::string> spec_refs;
};

enum class DomainLayer { Business, Program };
// Return the wire spelling of the layer.
[[nodiscard]] std::string_view to_string(DomainLayer layer) noexcept;

// A business or program domain before its functions go to a shard.
struct LocatedDomain {
    std::string id;
    DomainLayer layer = DomainLayer::Business;
    std::string name;
    std::vector<DomainFunction> functions;
};

// Source comments by "<path>\0<line>", with the path relative to the repository.
using LocatorCommentMap = std::unordered_map<std::string, std::string>;
// Build the key of LocatorCommentMap.
[[nodiscard]] std::string location_key(std::string_view path, std::size_t line);
// The repository path of a function as the locator prints it.
[[nodiscard]] std::string locator_path(const core::AnalysisContext& ctx, std::string_view file);

// Only approved code evidence can populate business membership.
[[nodiscard]] std::vector<LocatedDomain> build_domain_locator(
    const core::AnalysisContext& ctx, const BusinessDomainView& business,
    const ProgramDomainView& program, const LocatorCommentMap& comments = LocatorCommentMap{});

} // namespace anatomia::web_cache
