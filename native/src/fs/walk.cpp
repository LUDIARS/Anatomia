#include "fs/walk.hpp"

#include "fs/git_ignore.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <unicode/locid.h>
#include <unicode/uchar.h>
#include <unicode/unistr.h>
#include <unicode/utf16.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace anatomia::fs {
namespace {

namespace stdfs = std::filesystem;

// Bound reads through Lapilli's Lorica budget at the Node 22 string limit.
constexpr std::size_t kMaxTextBytes = 0x1fffffe8;

// Use a directory label in warnings instead of revealing a full path.
std::string project_name(std::string_view root) {
    auto path = lapilli::fs::from_utf8(root);
    while (path.has_relative_path() && !path.has_filename()) path = path.parent_path();
    if (!path.has_filename()) return "<filesystem root>";
    const auto name = icu::UnicodeString::fromUTF8(lapilli::fs::to_utf8(path.filename()));
    icu::UnicodeString clean;
    for (std::int32_t i = 0; i < name.length();) {
        const auto code = name.char32At(i);
        const auto category = u_charType(code);
        if (category == U_CONTROL_CHAR || category == U_FORMAT_CHAR ||
            category == U_LINE_SEPARATOR || category == U_PARAGRAPH_SEPARATOR) {
            clean.append(u'?');
        } else {
            clean.append(code);
        }
        i += U16_LENGTH(code);
    }
    std::string result;
    clean.toUTF8String(result);
    return result;
}

void warn_about_fallback(std::string_view root, GitIgnoreFailureKind failure, std::size_t skipped,
                         const WarningSink& warn) {
    if (failure != GitIgnoreFailureKind::Refused && skipped == 0) return;
    const auto cause = failure == GitIgnoreFailureKind::Refused
                           ? "git refused to report ignored paths"
                           : "git could not report ignored paths";
    auto message = "[anatomia/fs] " + project_name(root) + ": " + cause +
                   ". Falling back to the root .gitignore reader.";
    if (skipped != 0) {
        message += " " + std::to_string(skipped) +
                   " rule(s) cannot be expressed by the fallback and will NOT be excluded.";
    }
    warn(message);
}

// The marker's first ^gitdir: field is multiline. JS whitespace may include a line break.
bool points_to_worktree(std::string_view bytes) {
    const auto text = lapilli::text::to_utf16(bytes);
    constexpr std::u16string_view kBreaks = u"\r\n\u2028\u2029";
    constexpr std::u16string_view kPrefix = u"gitdir:";
    std::u16string_view remaining{text};
    while (!remaining.empty()) {
        if (remaining.starts_with(kPrefix)) {
            remaining.remove_prefix(kPrefix.size());
            const auto target = lapilli::text::js_trim_start(lapilli::text::to_utf8(remaining));
            auto line = lapilli::text::to_utf16(target);
            const auto end = line.find_first_of(kBreaks);
            if (end != line.npos) line.resize(end);
            std::ranges::replace(line, u'\\', u'/');
            return line.contains(u"/worktrees/");
        }
        const auto end = remaining.find_first_of(kBreaks);
        if (end == remaining.npos) break;
        remaining.remove_prefix(end + 1);
    }
    return false;
}

std::vector<stdfs::directory_entry> read_directory(const stdfs::path& path) {
    std::vector<stdfs::directory_entry> entries;
    std::error_code error;
    for (stdfs::directory_iterator it{path, error}; !error && it != stdfs::directory_iterator{};
         it.increment(error)) {
        entries.push_back(*it);
    }
    if (error) return {};
    // libuv's Unix scandir compares the raw names. Windows preserves enumeration order.
    if constexpr (stdfs::path::preferred_separator == '/') {
        std::ranges::sort(entries, [](const auto& left, const auto& right) {
            return left.path().native() < right.path().native();
        });
    }
    return entries;
}

std::string lower_extension(const stdfs::path& path) {
    auto extension = icu::UnicodeString::fromUTF8(lapilli::fs::to_utf8(path.extension()));
    extension.toLower(icu::Locale::getRoot());
    std::string result;
    extension.toUTF8String(result);
    return result;
}

} // namespace

const DirectorySet& exclude_dirs() {
    static const DirectorySet names{"node_modules", "dist", ".git", ".anatomia"};
    return names;
}

// Keep unsupported patterns in order so the fallback warning is reproducible.
GitignoreDirScan scan_gitignore_dirs(std::string_view root) {
    GitignoreDirScan result;
    const auto file =
        lapilli::fs::read_file(lapilli::fs::from_utf8(root) / ".gitignore", kMaxTextBytes);
    if (file.status != lapilli::fs::ReadStatus::ok) return result;
    std::string_view remaining{file.bytes};
    while (!remaining.empty()) {
        const auto end = remaining.find('\n');
        const auto line = lapilli::text::js_trim(remaining.substr(0, end));
        remaining.remove_prefix(end == remaining.npos ? remaining.size() : end + 1);
        if (line.empty() || line.starts_with('#') || line.starts_with('!')) continue;
        const auto name = line.ends_with('/') ? line.substr(0, line.size() - 1) : line;
        if (name.empty() || name.find_first_of("*?[/") != name.npos) {
            result.skipped.push_back(line);
        } else {
            result.dirs.add(name);
        }
    }
    return result;
}

bool is_nested_working_tree(std::string_view path,
                            std::span<const stdfs::directory_entry> entries) {
    const auto marker = std::ranges::find_if(
        entries, [](const auto& entry) { return entry.path().filename() == ".git"; });
    if (marker == entries.end()) return false;
    std::error_code error;
    const auto status = marker->symlink_status(error);
    if (error) return false;
    if (stdfs::is_directory(status)) return true;
    if (!stdfs::is_regular_file(status)) return false;
    const auto file = lapilli::fs::read_file(lapilli::fs::from_utf8(path) / ".git", kMaxTextBytes);
    return file.status == lapilli::fs::ReadStatus::ok && points_to_worktree(file.bytes);
}

// Use a stack for the recursive walk, applying directory exclusions before descent.
std::vector<std::string> collect_files_by_ext(std::string_view dir, const ExtensionSet& exts,
                                              const DirectorySet& excluded,
                                              const IgnorePredicate& is_ignored) {
    const auto root = lapilli::fs::from_utf8(dir);
    std::vector<std::string> result;
    std::vector<stdfs::path> stack{root};
    while (!stack.empty()) {
        const auto current = std::move(stack.back());
        stack.pop_back();
        const auto entries = read_directory(current);
        if (current != root && is_nested_working_tree(lapilli::fs::to_utf8(current), entries))
            continue;
        for (const auto& entry : entries) {
            std::error_code error;
            const auto status = entry.symlink_status(error);
            if (error) continue;
            const bool directory = stdfs::is_directory(status);
            if (directory) {
                if (excluded.has(lapilli::fs::to_utf8(entry.path().filename()))) continue;
            } else if (!stdfs::is_regular_file(status) ||
                       !exts.has(lower_extension(entry.path()))) {
                continue;
            }
            auto full = entry.path().lexically_normal();
            if (is_ignored) {
                auto relative =
                    lapilli::fs::to_posix(full.lexically_relative(root.lexically_normal()));
                std::ranges::replace(relative, '\\', '/');
                if (is_ignored(relative, directory)) continue;
            }
            if (directory)
                stack.push_back(std::move(full));
            else
                result.push_back(lapilli::fs::to_utf8(full));
        }
    }
    return result;
}

IgnorePolicy build_ignore_policy(std::string_view root, const WarningSink& warn) {
    auto result = query_git_ignored_paths(root);
    if (result) {
        return {exclude_dirs(),
                [paths = std::move(result).value()](std::string_view path, bool directory) {
                    return (directory ? paths.dirs : paths.files).has(std::string{path});
                }};
    }
    const auto scan = scan_gitignore_dirs(root);
    warn_about_fallback(root, result.error().kind, scan.skipped.size(), warn);
    auto excluded = exclude_dirs();
    for (const auto& name : scan.dirs) excluded.add(name);
    return {std::move(excluded), [](std::string_view, bool) { return false; }};
}

std::vector<std::string> collect_project_files(std::string_view root, const ExtensionSet& exts,
                                               const WarningSink& warn) {
    const auto policy = build_ignore_policy(root, warn);
    return collect_files_by_ext(root, exts, policy.exclude_dirs, policy.is_ignored);
}

} // namespace anatomia::fs
