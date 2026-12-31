#pragma once

#include "common/expected.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::web {

// Tela's reader accepts at most 8 MiB.
inline constexpr std::size_t kSourceViewMaxBytes = std::size_t{8} * 1024 * 1024;

// A refusal the user can act on. The reason is part of the HTTP contract.
struct SourceViewFailure {
    std::string_view reason;
    std::string message;
};

template <class T>
using SourceViewResult = Expected<T, SourceViewFailure>;

// A file and line checked against the registered project and the current file contents.
struct SourceTarget {
    std::string absolute_path;
    // Relative to the repository after links are followed, with forward slashes.
    std::string file;
    std::size_t line = 0;
    std::size_t line_count = 0;
    bool stale = false;
};

// The browser supplies only the file and the line. A value of another JSON type is nullopt.
struct SourceTargetRequest {
    std::string_view repo_path;
    std::span<const std::string> analyzed_files;
    std::optional<std::string_view> file;
    std::optional<double> line;
    std::optional<std::string> analyzed_content_hash;
};

// path.relative(repo, file).split(sep).join("/"). A backslash is an ordinary POSIX character.
[[nodiscard]] std::string source_relative(std::string_view repo_path, std::string_view file);
// CRLF, LF and a bare CR each end a line. An empty file has one line.
[[nodiscard]] std::size_t count_source_lines(std::string_view text) noexcept;
// Refuse anything outside the analyzed files before touching the disk, then check the resolved
// path again after following links. Throws only if the checked file becomes unreadable.
[[nodiscard]] SourceViewResult<SourceTarget> resolve_source_target(
    const SourceTargetRequest& request);

} // namespace anatomia::web
