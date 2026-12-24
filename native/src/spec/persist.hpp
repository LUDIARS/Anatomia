// Domain: spec-linkage
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "spec/error.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::spec {

inline constexpr std::string_view kSpecLinksRel = "spec/data/spec-links.json";

// Join the committed artifact path with the repository root.
[[nodiscard]] std::string spec_links_path(std::string_view repo_root);

// A missing file is an empty initial state. A malformed artifact is an error.
[[nodiscard]] Expected<std::vector<Link>, SpecDiagnostic> load_ratified_links(
    std::string_view repo_root) noexcept;

// Write only ratified pairs in the agreed en-US order and return the written path.
[[nodiscard]] Expected<std::string, SpecDiagnostic> save_ratified_links(
    std::string_view repo_root, std::span<const Link> links);

} // namespace anatomia::spec
