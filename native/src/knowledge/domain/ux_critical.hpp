// Domain: domain-modeling
#pragma once

#include "knowledge/types.hpp"

#include <lapilli/ordered.hpp>

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::knowledge {

// Restrict UX evidence to direct screen entries and declaring files.
struct UxCriticalSurface {
    std::vector<std::string> entry_code_symbol_ids;
    std::vector<std::string> screen_files;
};

// Show how the declared mark and inferred evidence compare.
struct UxCriticalFinding {
    std::string domain_id;
    bool ux_critical = false;
    std::optional<bool> declared;
    bool derived = false;
    std::vector<std::string> evidence;
    bool conflict = false;
};

// Link a detection domain to the symbols implementing it.
struct DetectionDomainImplementors {
    std::string domain;
    std::vector<std::string> implementors;
};

using SourcePathLookup = std::function<std::optional<std::string>(std::string_view)>;

// Combine explicit UX declarations with direct screen ownership evidence.
[[nodiscard]] std::vector<UxCriticalFinding> derive_ux_critical_domains(
    const KnowledgeGraph& state, const UxCriticalSurface& surface,
    const SourcePathLookup& source_path_of = SourcePathLookup{});
// Select the identifiers whose final UX status calls for stronger review.
[[nodiscard]] lapilli::OrderedSet<std::string> ux_critical_domain_ids(
    std::span<const UxCriticalFinding> findings);
// Translate critical ownership into the corresponding detection domains.
[[nodiscard]] std::vector<std::string> resolve_ux_critical_detection_domains(
    const KnowledgeGraph& state, const lapilli::OrderedSet<std::string>& ux_critical_ids,
    std::span<const DetectionDomainImplementors> implementors_of);

} // namespace anatomia::knowledge
