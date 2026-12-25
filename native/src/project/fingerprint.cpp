// @spec 増分の仕組み（2 段）
#include "project/fingerprint.hpp"

#include "dag/hash.hpp"
#include "fs/walk.hpp"
#include "project/paths.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <iostream>

namespace anatomia::project {
namespace {
using Paths = std::map<std::string, std::string, lapilli::text::JsLess>;
ProjectResult<bool> excluded(std::string_view file, std::span<const std::string> roots) {
    for (const auto& root : roots) {
        const auto relative = path::relative(root, file);
        if (!relative)
            return Unexpected{ProjectError{std::string{node_path::to_string(relative.error())}}};
        if (relative->empty() || (!relative->starts_with("..") && !path::is_absolute(*relative)))
            return true;
    }
    return false;
}
} // namespace

ProjectResult<std::optional<std::string>> Fingerprints::content_hash(const std::string& file) {
    const auto location = lapilli::fs::from_utf8(file);
    std::error_code ec;
    const auto size = std::filesystem::file_size(location, ec);
    if (ec) return std::optional<std::string>{};
    const auto modified = std::filesystem::last_write_time(location, ec);
    if (ec) return std::optional<std::string>{};
    const auto cached = memo_.find(file);
    if (cached != memo_.end() && cached->second.size == size && cached->second.modified == modified)
        return std::optional{cached->second.hash};
    const auto data = lapilli::fs::read_file(location, 0x7fffffff);
    if (data.status != lapilli::fs::ReadStatus::ok) return std::optional<std::string>{};
    auto digest = dag::sha256_hex(data.bytes);
    if (!digest) return Unexpected{ProjectError{"file digest failed"}};
    memo_.insert_or_assign(file, Entry{size, modified, *digest});
    return std::optional{std::move(*digest)};
}

ProjectResult<std::string> Fingerprints::compute_fingerprint(
    std::string_view root, std::span<const std::string> config_dirs,
    std::span<const std::string> exclude_dirs) {
    Paths stamps;
    const auto warn = [](std::string_view text) { std::cerr << text << '\n'; };
    const auto collect = [&](std::string_view dir,
                             const fs::ExtensionSet& extensions) -> ProjectResult<std::monostate> {
        for (const auto& file : fs::collect_project_files(dir, extensions, warn)) {
            auto skip = excluded(file, exclude_dirs);
            if (!skip) return Unexpected{skip.error()};
            if (*skip || stamps.contains(file)) continue;
            auto hash = content_hash(file);
            if (!hash) return Unexpected{hash.error()};
            if (*hash) stamps.emplace(file, std::move(**hash));
        }
        return std::monostate{};
    };
    const auto sources = collect(root, fs::fingerprint_source_exts());
    if (!sources) return Unexpected{sources.error()};
    const auto version = path::join(root, "ProjectSettings/ProjectVersion.txt");
    auto hash = content_hash(version);
    if (!hash) return Unexpected{hash.error()};
    if (*hash) stamps.emplace(version, std::move(**hash));
    for (const auto& dir : config_dirs) {
        const auto result = collect(dir, {".md", ".mjs", ".js", ".json"});
        if (!result) return Unexpected{result.error()};
    }
    std::string input;
    for (const auto& [file, digest] : stamps) input += slashes(file) + '\0' + digest + '\n';
    auto fingerprint = dag::sha256_hex(input);
    if (!fingerprint) return Unexpected{ProjectError{"fingerprint digest failed"}};
    return fingerprint->substr(0, 32);
}
} // namespace anatomia::project
