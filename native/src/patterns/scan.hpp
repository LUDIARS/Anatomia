#pragma once

#include "frameworks/scan_text.hpp"
#include "patterns/detect.hpp"

#include <map>
#include <set>

namespace anatomia::patterns::detail {
namespace scan = frameworks::scan;
using Kind = AccessPatternKind;
using Names = std::set<std::string>;
using Ownership = std::map<AnchorId, Names>;

struct Use {
    std::string name;
    std::string access;
    std::string path;
    std::size_t line;
    std::string enclosing;
};
struct Declaration {
    AccessPattern item;
    std::string source{};
    bool preset = false;
};
struct Evidence {
    scan::Matcher matcher;
    std::vector<Declaration> declarations;
    std::vector<Use> uses;
    std::vector<Use> network_refs;
    std::vector<std::pair<std::string, std::string>> aliases;
};
// Find declarations and usages, then resolve injected network clients in a second pass.
void gather(Evidence& evidence, std::span<const ScanFile> files, std::string_view repo);
// Filter out policy results before resolving ownership.
[[nodiscard]] Ownership ownership(std::span<const domains::DetectionResult> results);
} // namespace anatomia::patterns::detail
