#include "web/source_view_target.hpp"

#include "common/js/node_path.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <utility>

namespace anatomia::web {
namespace {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif

Unexpected<SourceViewFailure> refuse(std::string_view reason, std::string message) {
    return Unexpected(SourceViewFailure{reason, std::move(message)});
}

bool is_inside(std::string_view root, std::string_view candidate) {
    const auto relative = path::relative(root, candidate);
    if (!relative || relative->empty() || *relative == "..") return false;
    const bool parent = relative->starts_with("..") && relative->at(2) == path::kSep;
    return !parent && !path::is_absolute(*relative);
}

// Resolve every link, as fs.realpath does. A failure means the file cannot be opened.
std::optional<std::string> real_path(std::string_view name) {
    std::error_code error;
    const auto resolved = std::filesystem::canonical(lapilli::fs::from_utf8(name), error);
    if (error) return std::nullopt;
    return lapilli::fs::to_utf8(resolved);
}

struct Locations {
    std::string root;
    std::string target;
};

SourceViewResult<Locations> locate(const SourceTargetRequest& request, std::string_view file) {
    const auto root = path::resolve(request.repo_path);
    const auto requested = root ? path::resolve(*root, file) : root;
    if (!requested || !is_inside(*root, *requested))
        return refuse("outside-repository", "登録されたプロジェクトの外のファイルは開けません。");
    if (!std::ranges::any_of(request.analyzed_files, [&](const std::string& analyzed) {
            return source_relative(*root, analyzed) == file;
        })) {
        return refuse(
            "not-analyzed",
            "解析結果に含まれないファイルは開けません。再解析してから選び直してください。");
    }
    auto real_root = real_path(*root);
    auto real_target = real_root ? real_path(*requested) : std::nullopt;
    if (!real_target) {
        return refuse("missing-file",
                      "ファイルが見つかりません。解析後に移動・削除された可能性があります。"
                      "再解析してから選び直してください。");
    }
    if (!is_inside(*real_root, *real_target))
        return refuse("outside-repository", "リンク先がプロジェクトの外にあるため開けません。");
    return Locations{std::move(*real_root), std::move(*real_target)};
}
} // namespace

std::string source_relative(std::string_view repo_path, std::string_view file) {
    auto relative = path::relative(repo_path, file);
    if (!relative) return std::string(file);
    if constexpr (path::kSep != '/') std::ranges::replace(*relative, path::kSep, '/');
    return std::move(*relative);
}

std::size_t count_source_lines(std::string_view text) noexcept {
    if (text.empty()) return 1;
    std::size_t breaks = 0;
    char previous = '\0';
    for (const char unit : text) {
        if (unit == '\r' || (unit == '\n' && previous != '\r')) ++breaks;
        previous = unit;
    }
    return previous == '\r' || previous == '\n' ? breaks : breaks + 1;
}

SourceViewResult<SourceTarget> resolve_source_target(const SourceTargetRequest& request) {
    if (!request.file || request.file->empty() || request.file->contains('\0') ||
        path::is_absolute(*request.file)) {
        return refuse("invalid-request", "ファイルはプロジェクト内の相対パスで指定してください。");
    }
    if (!request.line || !lapilli::js_math::js_is_safe_integer(*request.line) ||
        *request.line < 1) {
        return refuse("invalid-request", "行番号は 1 以上の整数で指定してください。");
    }
    const auto line = static_cast<std::size_t>(*request.line);
    const auto found = locate(request, *request.file);
    if (!found) return Unexpected(found.error());

    const auto real = lapilli::fs::from_utf8(found->target);
    if (!std::filesystem::is_regular_file(real))
        return refuse("not-a-file", "ファイルではないため開けません。");
    if (std::filesystem::file_size(real) > kSourceViewMaxBytes)
        return refuse("too-large", "8 MiB を超えるファイルはソースビューアで開けません。");
    const auto bytes = lapilli::fs::read_file_or_throw(real, kSourceViewMaxBytes);
    const auto line_count = count_source_lines(bytes);
    if (line > line_count) {
        return refuse("line-out-of-range",
                      std::to_string(line) + " 行目はありません (現在 " +
                          std::to_string(line_count) +
                          " 行)。ファイルが変更された可能性があります。再解析するか、"
                          "先頭から開いてください。");
    }
    const bool stale = request.analyzed_content_hash &&
                       *request.analyzed_content_hash != lapilli::crypto::sha256_hex(bytes);
    return SourceTarget{found->target, source_relative(found->root, found->target), line,
                        line_count, stale};
}

} // namespace anatomia::web
