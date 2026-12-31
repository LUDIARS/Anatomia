#include "review/locator.hpp"

#include "core/analyze.hpp"
#include "frameworks/scan_text.hpp"

#include <algorithm>
#include <cmath>

namespace anatomia::review::detail {

Locator::Locator(const core::AnalysisContext& ctx) : repo_(ctx.repo_path) {
    const auto& nodes = ctx.graph.raw().nodes;
    nodes_.reserve(nodes.size());
    for (const auto& [id, node] : nodes) nodes_.insert_or_assign(node.id.value, &node);
}

std::string Locator::file(std::string_view path) const {
    return frameworks::scan::relative(repo_, path);
}

const CodeNode* Locator::node(const AnchorId& anchor) const {
    const auto found = nodes_.find(anchor.value);
    return found == nodes_.end() ? nullptr : found->second;
}

ReviewLocation Locator::at(const AnchorId& anchor) const {
    const auto* found = node(anchor);
    if (!found) return {.anchor = anchor, .name = anchor.value, .file = {}, .line = 0};
    return {.anchor = anchor,
            .name = found->name,
            .file = file(found->source_range.file_path),
            .line = found->source_range.start.line + 1};
}

int compare(std::string_view left, std::string_view right) {
    return lapilli::text::js_compare(left, right);
}

bool location_before(const ReviewLocation& left, const ReviewLocation& right) {
    if (const auto order = compare(left.file, right.file)) return order < 0;
    if (left.line != right.line) return left.line < right.line;
    return compare(left.name, right.name) < 0;
}

void sort_text(std::vector<std::string>& values) {
    std::ranges::stable_sort(values, lapilli::text::JsLess{});
}

void sort_anchors(std::vector<AnchorId>& values) {
    std::ranges::stable_sort(values, lapilli::text::JsLess{}, &AnchorId::value);
}

std::size_t slice_end(std::size_t size, double limit) {
    if (std::isnan(limit)) return 0;
    const auto whole = std::trunc(limit);
    if (whole >= static_cast<double>(size)) return size;
    if (whole >= 0) return static_cast<std::size_t>(whole);
    // A negative end counts from the back.
    const auto rest = static_cast<double>(size) + whole;
    return rest > 0 ? static_cast<std::size_t>(rest) : 0;
}

} // namespace anatomia::review::detail
