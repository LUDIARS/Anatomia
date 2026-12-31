// @spec verify — 5 ゲート検証パイプライン
#include "core/diff_source.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::core::detail {
namespace {
// split(/\r?\n/)
std::vector<std::string_view> diff_lines(std::string_view text) {
    std::vector<std::string_view> lines;
    for (;;) {
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        if (end == std::string_view::npos) {
            lines.push_back(line);
            return lines;
        }
        if (line.ends_with('\r')) line.remove_suffix(1);
        lines.push_back(line);
        text.remove_prefix(end + 1);
    }
}

std::string join_lines(const std::vector<std::string_view>& lines) {
    std::string text;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) text += '\n';
        text += lines[i];
    }
    return text;
}

// The start of the next line under the m flag, which also breaks at CR, U+2028 and U+2029.
std::size_t next_line(std::string_view text, std::size_t from) {
    for (auto at = from; at < text.size(); ++at) {
        if (text[at] == '\n' || text[at] == '\r') return at + 1;
        if (text.substr(at).starts_with("\u2028") || text.substr(at).starts_with("\u2029"))
            return at + 3;
    }
    return std::string_view::npos;
}

// The part after a tab is a timestamp. It ends the path only when no line break follows it.
std::string without_timestamp(std::string text) {
    std::size_t tail = 0;
    for (auto at = next_line(text, 0); at != std::string_view::npos; at = next_line(text, at))
        tail = at;
    const auto tab = text.find('\t', tail);
    if (tab != std::string::npos) text.erase(tab);
    return text;
}

std::optional<std::string> header_path(std::string_view raw) {
    auto path = without_timestamp(lapilli::text::js_trim(raw));
    if (path.empty() || path == "/dev/null") return std::nullopt;
    if (path.starts_with("a/") || path.starts_with("b/")) path.erase(0, 2);
    return path;
}

// Calls visit(path) for each complete header pair until it returns false.
template <class Visit>
void each_header(std::string_view diff, Visit visit) {
    std::optional<std::string> old_path;
    auto awaiting = false;
    for (const auto line : diff_lines(diff)) {
        if (line.starts_with("--- ")) {
            old_path = header_path(line.substr(4));
            awaiting = true;
            continue;
        }
        if (!awaiting || !line.starts_with("+++ ")) continue;
        auto path = header_path(line.substr(4));
        if (!visit(path ? std::move(path) : std::exchange(old_path, std::nullopt))) return;
        awaiting = false;
        old_path.reset();
    }
}

bool looks_like_diff(std::string_view input) {
    for (std::size_t at = 0; at != std::string_view::npos && at <= input.size();
         at = next_line(input, at)) {
        const auto rest = input.substr(at);
        if (rest.starts_with("diff --git ")) return true;
        if (!rest.starts_with("@@ ")) continue;
        const auto end = next_line(input, at);
        const auto line = end == std::string_view::npos ? rest : input.substr(at, end - at);
        if (line.find(" @@", 3) != std::string_view::npos) return true;
    }
    return false;
}
} // namespace

std::optional<std::string> diff_target_path(std::string_view diff) {
    std::optional<std::string> result;
    each_header(diff, [&](std::optional<std::string> path) {
        result = std::move(path);
        return false;
    });
    return result;
}

std::vector<std::string> diff_target_paths(std::string_view diff) {
    std::vector<std::string> paths;
    each_header(diff, [&](std::optional<std::string> path) {
        if (path && !path->empty() && std::ranges::find(paths, *path) == paths.end())
            paths.push_back(std::move(*path));
        return true;
    });
    return paths;
}

std::vector<DiffSection> split_diff_by_file(std::string_view diff) {
    if (diff_target_paths(diff).size() <= 1) return {};
    std::vector<std::vector<std::string_view>> groups;
    std::vector<std::string_view> current;
    for (const auto line : diff_lines(diff)) {
        if (line.starts_with("diff --git ") && !current.empty())
            groups.push_back(std::exchange(current, {}));
        current.push_back(line);
    }
    if (!current.empty()) groups.push_back(std::move(current));
    std::vector<DiffSection> sections;
    for (const auto& group : groups) {
        auto text = join_lines(group);
        auto path = diff_target_path(text);
        if (path && !path->empty()) sections.push_back({std::move(*path), std::move(text)});
    }
    if (sections.size() <= 1) return {};
    return sections;
}

std::string source_from_diff(std::string_view input) {
    if (!looks_like_diff(input)) return std::string{input};
    std::vector<std::string_view> lines;
    auto in_hunk = false;
    for (const auto line : diff_lines(input)) {
        if (line.starts_with("@@")) {
            in_hunk = true;
            continue;
        }
        if (!in_hunk) continue;
        if (line.starts_with("diff --git ") || line.starts_with("index ")) {
            in_hunk = false;
            continue;
        }
        if (line.starts_with("+++") || line.starts_with("---") || line.starts_with("\\ No newline"))
            continue;
        if (line.starts_with('+') || line.starts_with(' ')) lines.push_back(line.substr(1));
    }
    return lines.empty() ? std::string{input} : join_lines(lines);
}
} // namespace anatomia::core::detail
