#pragma once

#include "common/types.hpp"
#include "domains/core/detect.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace anatomia::domains {

// A specification clause that explains a domain through the best of its links.
struct DomainSpecRef {
    std::string clause_id;
    std::string heading;
    std::string file;
    std::string excerpt;
    double confidence = 0;
    LinkEvidence evidence = LinkEvidence::Explicit;
};

// The implementors of a domain and the specification that says what it is for.
struct DomainView {
    std::string domain;
    std::size_t implementor_count = 0;
    bool conforms = false;
    std::size_t violation_count = 0;
    std::vector<AnchorId> implementors;
    std::vector<DomainSpecRef> spec_refs;
    std::optional<std::string> description;
};
[[nodiscard]] Json encode(const DomainView& view);

// Implementor anchor to source file. Links are anchored at files and implementors at functions,
// so a link reaches a domain through any function of its file.
using AnchorFiles = std::unordered_map<std::string, std::string>;

// One view per semantic domain with an implementor, the largest first.
[[nodiscard]] std::vector<DomainView> build_domain_view(
    std::span<const DetectionResult> domains, std::span<const Link> links,
    std::span<const SpecClause> clauses, const AnchorFiles& anchor_files = AnchorFiles{});

} // namespace anatomia::domains
