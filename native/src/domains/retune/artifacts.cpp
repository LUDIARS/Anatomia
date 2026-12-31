#include "domains/retune/artifacts.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <system_error>

namespace anatomia::domains::retune::detail {
namespace fs = std::filesystem;
namespace files = lapilli::fs;

// Only the root is caller-selected. Never follow repository-controlled directory links.
fs::path directory(std::string_view repo, std::string_view relative) {
    if (repo.contains('\0')) throw std::invalid_argument("invalid repository path");
    auto path = files::from_utf8(repo).lexically_normal();
    for (const auto& part : files::from_utf8(relative)) {
        path /= part;
        if (fs::is_symlink(fs::symlink_status(path)))
            throw std::invalid_argument("symbolic link in retune directory");
    }
    return path;
}

fs::path child(const fs::path& parent, std::string_view name) {
    if (name.empty() || name == "." || name == ".." || name.contains('\0') ||
        name.find_first_of("/\\") != std::string_view::npos)
        throw std::invalid_argument("invalid retune artifact name");
    const auto leaf = files::from_utf8(name);
    if (leaf.has_root_path()) throw std::invalid_argument("rooted retune artifact name");
    const auto path = parent / leaf;
    const auto kind = fs::symlink_status(path);
    if (fs::exists(kind) && !fs::is_regular_file(kind))
        throw std::invalid_argument("retune artifact must be a regular file");
    return path;
}

// Node's nonrecursive readdir uses byte order. An absent directory has no optional inputs.
std::vector<std::string> entries(const fs::path& path) {
    std::vector<std::string> result;
    std::error_code error;
    fs::directory_iterator it(path, error);
    lapilli::Budget budget(
        {lapilli::unlimited, files::ListOptions{}.max_entries, lapilli::unlimited, 0},
        "retune directory");
    for (; !error && it != fs::directory_iterator{}; it.increment(error)) {
        budget.charge(0, 1);
        result.push_back(files::to_utf8(it->path().filename()));
    }
    if (error) return {};
    std::ranges::sort(result);
    return result;
}

std::optional<std::string> read(const fs::path& file) {
    constexpr std::size_t kMaxStringBytes = 0x1fffffe8;
    const auto data = files::read_file(file, kMaxStringBytes);
    if (data.status != files::ReadStatus::ok) return std::nullopt;
    return lapilli::text::sanitize_utf8(data.bytes);
}

// Reject invalid counters before narrowing a JSON number to the native history type.
std::size_t count_field(const Json& object, std::string_view key) {
    const auto& field = object.at(key);
    constexpr double kSafeInteger = 9007199254740991.0;
    if (!field.is_number()) throw std::invalid_argument("invalid retune counter");
    const double value = field.get<double>();
    if (value < 0 || value > kSafeInteger ||
        value > static_cast<double>(std::numeric_limits<std::size_t>::max()) ||
        value != std::floor(value))
        throw std::invalid_argument("invalid retune counter");
    return static_cast<std::size_t>(value);
}

void write_json(const fs::path& file, const Json& value) {
    files::write_file_atomic(file, lapilli::json::stringify(value, 2) + "\n");
}

} // namespace anatomia::domains::retune::detail
