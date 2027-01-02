#include "web_cache/domain_locator_comments.hpp"

#include "core/analyze.hpp"
#include "frameworks/scan_text.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <optional>
#include <ranges>
#include <span>

namespace anatomia::web_cache {
namespace {
namespace path = frameworks::scan::path;
constexpr std::size_t kMaxSourceBytes = 0x1fffffe8;
constexpr std::size_t kCommentLines = 8;
constexpr long long kCommentLength = 300;

// text.split(/\r?\n/)
std::vector<std::string> split_lines(std::string_view text) {
    auto lines = lapilli::text::split(text, '\n');
    for (auto& line : std::span{lines}.first(lines.size() - 1))
        if (line.ends_with('\r')) line.pop_back();
    return lines;
}

// Remove the comment marker of a trimmed line, or return nothing when it is not a comment.
std::optional<std::string_view> comment_text(std::string_view line) {
    const auto skip = [&](std::string_view prefix) {
        const bool found = line.starts_with(prefix);
        if (found) line.remove_prefix(prefix.size());
        return found;
    };
    if (skip("//"))
        static_cast<void>(skip("/"));
    else if (skip("/*"))
        static_cast<void>(skip("*"));
    else if (skip("*"))
        static_cast<void>(skip("/"));
    else
        return std::nullopt;
    static_cast<void>(skip(" "));
    return line;
}

// The comment block that ends on the line above a function.
std::string comment_above(std::span<const std::string> lines, std::size_t line) {
    std::vector<std::string> block;
    for (std::size_t up = 1; up <= std::min(kCommentLines, line); ++up) {
        if (line - up >= lines.size()) break;
        const auto raw = lapilli::text::js_trim(lines[line - up]);
        const auto text = comment_text(raw);
        if (!text) break;
        block.emplace_back(*text);
    }
    std::ranges::reverse(block);
    return lapilli::text::js_slice(lapilli::text::js_trim(lapilli::text::js_join(block, " ")), 0,
                                   kCommentLength);
}

// Resolve a file under the repository. Anything else is refused without being opened.
std::optional<std::string> inside(std::string_view repo, std::string_view file) {
    const auto root = path::resolve(repo);
    const auto absolute = path::resolve(repo, file);
    if (!root || !absolute || path::is_absolute(file) || file.starts_with("..") ||
        !absolute->starts_with(*root + path::kSep))
        return std::nullopt;
    return *absolute;
}
} // namespace

LocatorComments read_locator_comments(const core::AnalysisContext& ctx) {
    lapilli::OrderedMap<std::string, lapilli::OrderedSet<std::size_t>> by_path;
    for (const auto& fn : ctx.functions) {
        const auto file = locator_path(ctx, fn.source_range.file_path);
        if (!by_path.has(file)) by_path.set(file, {});
        by_path.get(file)->add(fn.source_range.start.line);
    }
    LocatorComments result;
    for (const auto& [file, wanted] : by_path) {
        if (file.empty()) continue;
        const auto absolute = inside(ctx.repo_path, file);
        if (!absolute) {
            result.unavailable.push_back(file + ": outside repository");
            continue;
        }
        const auto source =
            lapilli::fs::read_file(lapilli::fs::from_utf8(*absolute), kMaxSourceBytes);
        if (source.status != lapilli::fs::ReadStatus::ok) {
            result.unavailable.push_back(
                file + ": " +
                (source.status == lapilli::fs::ReadStatus::missing
                     ? "ENOENT: no such file or directory, open '" + *absolute + "'"
                     : source.error));
            continue;
        }
        const auto lines = split_lines(lapilli::text::sanitize_utf8(source.bytes));
        for (const auto line : wanted)
            if (auto text = comment_above(lines, line); !text.empty())
                result.comments.insert_or_assign(location_key(file, line), std::move(text));
    }
    return result;
}

} // namespace anatomia::web_cache
