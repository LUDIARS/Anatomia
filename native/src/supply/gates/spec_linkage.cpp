// @spec verify — 5 ゲート検証パイプライン
#include "supply/gates/spec_linkage.hpp"

#include "supply/gates/findings.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>

#include <algorithm>
#include <string>
#include <unordered_map>
#include <utility>

namespace anatomia::supply {
namespace {
// Applied in strict mode when the caller gives no cutoff.
constexpr double kStrictMinConfidence = 0.5;

std::string normalize_path(std::string_view path) {
    std::string result{path};
    std::ranges::replace(result, '\\', '/');
    if (result.starts_with("./")) result.erase(0, 2);
    return result;
}

bool ends_at_segment(std::string_view path, std::string_view tail) {
    return path.size() > tail.size() && path.ends_with(tail) &&
           path[path.size() - tail.size() - 1] == '/';
}

// Linkers emit absolute paths while a diff carries repository-relative ones, so a file link
// also matches when either path is the tail of the other at a segment boundary.
class Linkage {
public:
    explicit Linkage(const std::optional<std::vector<Link>>& links) {
        if (!links) return;
        for (const auto& link : *links) {
            const auto [entry, added] = by_from_.try_emplace(link.from.value, link.confidence);
            if (!added && link.confidence > entry->second) entry->second = link.confidence;
            by_path_.push_back({normalize_path(link.from.value), link.confidence});
        }
    }

    [[nodiscard]] std::optional<double> best(const AnchorId& anchor, std::string_view path) const {
        std::optional<double> result;
        if (const auto found = by_from_.find(anchor.value); found != by_from_.end())
            result = found->second;
        const auto target = normalize_path(path);
        for (const auto& link : by_path_) {
            if (link.path != target && !ends_at_segment(link.path, target) &&
                !ends_at_segment(target, link.path))
                continue;
            if (!result || link.confidence > *result) result = link.confidence;
        }
        return result;
    }

private:
    struct PathLink {
        std::string path;
        double confidence;
    };
    std::unordered_map<std::string, double> by_from_;
    std::vector<PathLink> by_path_;
};

SupplyResult<GateResult> run(double min_confidence, const DiffInput& input) {
    const Linkage linkage{input.links};
    std::vector<AnchorId> orphans;
    std::vector<AnchorId> weak;
    std::vector<std::string> orphan_lines;
    std::vector<std::string> weak_lines;
    for (const auto& function : input.changed) {
        if (!function.id || is_test_file_path(function.source_range.file_path)) continue;
        const auto best = linkage.best(*function.id, function.source_range.file_path);
        const auto line = "  - " + function.name + " [anchor=" + function.id->value;
        if (!best) {
            orphans.push_back(*function.id);
            orphan_lines.push_back(line + "]");
        } else if (*best < min_confidence) {
            weak.push_back(*function.id);
            weak_lines.push_back(line + ", best=" + lapilli::js_math::js_to_fixed(*best, 2) + "]");
        }
    }
    std::vector<std::string> parts;
    if (!orphan_lines.empty())
        parts.push_back(
            "Orphan code (no spec link). Link to a spec clause via @implements SPEC-xxx "
            "or add a spec clause:\n" +
            detail::sorted_lines(std::move(orphan_lines)));
    if (!weak_lines.empty())
        parts.push_back("Weakly-linked code (links exist but all below confidence " +
                        lapilli::json::number_to_js_string(min_confidence) +
                        "). Not an orphan — harden the link (ratify it via `anatomia links ratify` "
                        "or annotate @implements SPEC-xxx):\n" +
                        detail::sorted_lines(std::move(weak_lines)));
    // Weak links stay advisory in every mode.
    GateResult result{.gate = GateResult::Gate::SpecLinkage,
                      .pass = orphans.empty(),
                      .anchors = {},
                      .suggestion = std::nullopt};
    orphans.insert(orphans.end(), weak.begin(), weak.end());
    result.anchors = detail::sorted_anchors(std::move(orphans));
    if (!parts.empty()) result.suggestion = detail::join(parts, "\n");
    return result;
}
} // namespace

Gate spec_linkage_gate(bool strict, const SpecLinkageOptions& options) {
    const auto cutoff = options.min_confidence.value_or(strict ? kStrictMinConfidence : 0);
    return {.name = GateResult::Gate::SpecLinkage,
            .severity = strict ? RuleSeverity::Block : RuleSeverity::Warn,
            .run = [cutoff](const DiffInput& input) { return run(cutoff, input); }};
}
} // namespace anatomia::supply
