// @spec verify — 5 ゲート検証パイプライン
#include "supply/gates/types.hpp"

#include "supply/gates/findings.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <iterator>
#include <utility>

namespace anatomia::supply {
namespace detail {
std::string join(std::span<const std::string> items, std::string_view separator) {
    std::string text;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) text += separator;
        text += items[i];
    }
    return text;
}

std::vector<std::string> unique_strings(std::vector<std::string> items) {
    std::ranges::sort(items, lapilli::text::JsLess{});
    const auto rest = std::ranges::unique(items);
    items.erase(rest.begin(), rest.end());
    return items;
}

std::vector<AnchorId> sorted_anchors(std::vector<AnchorId> anchors) {
    std::ranges::sort(anchors, lapilli::text::JsLess{}, &AnchorId::value);
    return anchors;
}

std::vector<AnchorId> unique_anchors(std::vector<AnchorId> anchors) {
    anchors = sorted_anchors(std::move(anchors));
    const auto rest = std::ranges::unique(anchors, {}, &AnchorId::value);
    anchors.erase(rest.begin(), rest.end());
    return anchors;
}

std::string sorted_lines(std::vector<std::string> lines) {
    std::ranges::sort(lines, lapilli::text::JsLess{});
    return join(lines, "\n");
}
} // namespace detail

std::vector<AnchorId> changed_anchors(const DiffInput& input) {
    std::vector<AnchorId> anchors;
    for (const auto& function : input.changed)
        if (function.id) anchors.push_back(*function.id);
    return anchors;
}

bool is_test_file_path(std::string_view file_path) {
    const auto path = lapilli::text::ascii_lower(file_path);
    for (std::size_t start = 0;;) {
        const auto end = path.find_first_of("/\\", start);
        if (std::string_view{path}.substr(start, end - start) == "__tests__") return true;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    const auto slash = path.find_last_of("/\\");
    const auto name = std::string_view{path}.substr(slash == std::string::npos ? 0 : slash + 1);
    for (const std::string_view marker : {".test.", ".spec."}) {
        const auto at = name.find(marker);
        if (at != std::string_view::npos && at + marker.size() < name.size()) return true;
    }
    return false;
}

std::vector<FunctionNode> production_changed(const DiffInput& input) {
    std::vector<FunctionNode> functions;
    std::ranges::copy_if(input.changed, std::back_inserter(functions), [](const auto& function) {
        return !is_test_file_path(function.source_range.file_path);
    });
    return functions;
}
} // namespace anatomia::supply
