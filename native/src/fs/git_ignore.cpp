#include "fs/git_ignore.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/process.hpp>
#include <lapilli/text.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace anatomia::fs {
namespace {

// Use the Git exit status and diagnostic to distinguish a refusal from absence.
GitIgnoreFailure classify_git_error(const lapilli::process::Result& result) {
    if (result.spawn_error &&
        result.spawn_error->kind == lapilli::process::SpawnErrorKind::not_found) {
        return {GitIgnoreFailureKind::Unavailable, "git executable not found"};
    }
    auto message = lapilli::text::js_trim(lapilli::text::sanitize_utf8(result.err));
    const auto lower = lapilli::text::ascii_lower(message);
    if (lower.contains("not a git repository") || lower.contains("outside repository")) {
        return {GitIgnoreFailureKind::Unavailable, std::move(message)};
    }
    if (message.empty() && result.spawn_error) message = result.spawn_error->message;
    if (message.empty() && result.output_overflow) message = "stdout maxBuffer length exceeded";
    if (message.empty())
        message =
            "Command failed: git ls-files -z --others --ignored --exclude-standard --directory";
    return {GitIgnoreFailureKind::Refused, std::move(message)};
}

} // namespace

GitIgnoreResult query_git_ignored_paths(std::string_view root) {
    constexpr std::size_t kMaxBuffer = 64U << 20;
    lapilli::process::Spec spec;
    // Only untracked ignored paths are reported. Git keeps its own tracked-file precedence.
    spec.argv = {"git",       "ls-files",           "-z",         "--others",
                 "--ignored", "--exclude-standard", "--directory"};
    spec.cwd = lapilli::fs::from_utf8(root);
    spec.max_stdout = kMaxBuffer;
    spec.max_stderr = kMaxBuffer;
    const auto result = lapilli::process::run(spec);
    if (!result.ok()) return Unexpected(classify_git_error(result));

    GitIgnoredPaths paths;
    std::string_view remaining{result.out};
    while (!remaining.empty()) {
        const auto end = remaining.find('\0');
        auto entry = lapilli::text::sanitize_utf8(remaining.substr(0, end));
        remaining.remove_prefix(end == remaining.npos ? remaining.size() : end + 1);
        if (entry.empty()) continue;
        if (entry.ends_with('/')) {
            entry.pop_back();
            paths.dirs.add(entry);
        } else {
            paths.files.add(entry);
        }
    }
    return paths;
}

std::optional<GitIgnoredPaths> list_git_ignored_paths(std::string_view root) {
    auto result = query_git_ignored_paths(root);
    if (!result) return std::nullopt;
    return std::move(result).value();
}

} // namespace anatomia::fs
