// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "supply/error.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::supply {

// Task description with optional domain hints from the caller.
struct LandingTask {
    std::string description;
    std::optional<std::vector<std::string>> domain_hints;
};

using DomainDetector = std::function<SupplyResult<std::vector<std::string>>(const LandingTask&)>;

// Lookup for the layer assigned to a target.
struct LayerRules {
    std::function<std::optional<std::string>(std::string_view)> layer_for;
};

// Candidate precedent with optional layer and reference count.
struct Sibling {
    AnchorId anchor;
    std::string name;
    std::optional<std::string> layer;
    std::optional<std::size_t> references;
};

using SiblingLookup = std::function<SupplyResult<std::vector<Sibling>>(
    std::string_view, std::optional<std::string_view>)>;

// A target domain with an existing anchor or a proposed addition.
struct Landing {
    std::string domain;
    std::optional<AnchorId> anchor;
    std::optional<std::string> layer;
    double confidence = 0;
    std::optional<std::string> proposal;
};

// Select a sibling using layer preference and reference evidence.
[[nodiscard]] std::optional<Sibling> pick_precedent(std::span<const Sibling> siblings);
// Locate the task's domains and choose a precedent for each when available.
[[nodiscard]] SupplyResult<std::vector<Landing>> resolve_landing(const LandingTask& task,
                                                                 const DomainDetector& detector,
                                                                 const LayerRules& layer_rules,
                                                                 const SiblingLookup& siblings);

} // namespace anatomia::supply
