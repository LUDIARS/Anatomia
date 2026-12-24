#include "common/js/node_path.hpp"
#include "fs/walk.hpp"
#include "inspection.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <functional>
#include <map>
#include <stdexcept>

namespace anatomia::knowledge::detail {
namespace {
#ifdef _WIN32
namespace paths = node_path::win32;
#else
namespace paths = node_path::posix;
#endif

bool in_generated_data(std::string_view data, std::string_view file) {
    const auto relative = paths::relative(data, file);
    if (!relative) throw std::runtime_error(std::string{node_path::to_string(relative.error())});
    return relative->empty() || (!relative->starts_with("..") && !paths::is_absolute(*relative));
}
} // namespace

// Knowledge projections never stamp the selected write root's data tree. Unity's version
// file is a separate input, including in projects without a recognized source extension.
std::string projection_source_stamp(std::string_view root, std::string_view write_root) {
    const auto data = paths::join(write_root, "data");
    auto files =
        fs::collect_project_files(root, fs::fingerprint_source_exts(), [](std::string_view) {});
    std::erase_if(files, std::bind_front(in_generated_data, data));
    files.push_back(paths::join(root, "ProjectSettings/ProjectVersion.txt"));
    std::map<std::string, std::string, lapilli::text::JsLess> stamps;
    for (const auto& file : files) {
        if (stamps.contains(file)) continue;
        constexpr std::size_t kMaxBuffer = 0x7fffffff;
        const auto read = lapilli::fs::read_file(lapilli::fs::from_utf8(file), kMaxBuffer);
        // As in collectFileStamp, files that vanished since discovery contribute no record.
        if (read.status == lapilli::fs::ReadStatus::ok)
            stamps.emplace(file, lapilli::crypto::sha256_hex(read.bytes));
    }
    std::string material;
    for (const auto& [path, hash] : stamps) {
        std::string normalized = path;
        std::ranges::replace(normalized, '\\', '/');
        material += normalized;
        material.push_back('\0');
        material += hash;
        material.push_back('\n');
    }
    return lapilli::crypto::sha256_hex(material).substr(0, 32);
}
} // namespace anatomia::knowledge::detail
