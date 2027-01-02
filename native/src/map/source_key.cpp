#include "map/content_sources.hpp"
#include "map/detail.hpp"
#include "map/sources.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <system_error>

namespace anatomia::map {
namespace {
namespace fs = std::filesystem;
using Paths = std::set<std::string, detail::Utf16Less>;
constexpr std::size_t kMaxSourceBytes = 256U << 20U;
void add_path(Paths& paths, fs::path path) {
    // Node's path.join uses native separators before sorting the absolute paths.
    paths.insert(lapilli::fs::to_utf8(path.make_preferred()));
}
void list_dir(const fs::path& dir, Paths& paths) {
    std::error_code error;
    for (fs::directory_iterator it(dir, error); !error && it != fs::directory_iterator{};
         it.increment(error)) {
        add_path(paths, it->path());
    }
}
void hash_input(std::string& input, const fs::path& path, const fs::path& root) {
    auto rel = lapilli::fs::to_posix(path.lexically_relative(root));
    std::ranges::replace(rel, '\\', '/');
    rel += '\0';
    input += rel;
    if (input.size() > kMaxSourceBytes) throw std::length_error("domain-map sources");
    const auto file = lapilli::fs::read_file(path, kMaxSourceBytes - input.size());
    if (file.status == lapilli::fs::ReadStatus::too_large)
        throw std::length_error("domain-map sources");
    if (file.status == lapilli::fs::ReadStatus::ok)
        input += file.bytes;
    else {
        // Node updates the hash before awaiting readFile and repeats the
        // path in the catch block. Directory-only dirname rules hit this too.
        input += rel;
        input += "absent";
    }
    input += '\0';
}
} // namespace
MapResult<std::string> compute_map_source_key(
    std::string_view repo_path, const std::optional<std::string>& ontology_dir) noexcept {
    return detail::checked([&] {
        const auto root = fs::absolute(lapilli::fs::from_utf8(repo_path)).lexically_normal();
        Paths paths;
        add_path(paths, root / lapilli::fs::from_utf8(kContentSourcesRel));
        add_path(paths, root / ".anatomia" / "layers.json");
        if (ontology_dir)
            list_dir(fs::absolute(lapilli::fs::from_utf8(*ontology_dir)).lexically_normal(), paths);
        list_dir(root / lapilli::fs::from_utf8(kSpecFeatureRel), paths);
        const auto declared = detail::require(load_content_sources(lapilli::fs::to_utf8(root)));
        const auto files = declared.rules ? detail::require(collect_content_source_files(
                                                lapilli::fs::to_utf8(root), *declared.rules))
                                          : std::vector<std::string>{};
        for (const auto& file : files) add_path(paths, root / lapilli::fs::from_utf8(file));
        std::string input;
        for (const auto& path : paths) hash_input(input, lapilli::fs::from_utf8(path), root);
        return lapilli::crypto::sha256_hex(input).substr(0, 32);
    });
}
} // namespace anatomia::map
