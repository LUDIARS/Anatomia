#include "persistence.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>

#include <array>
#include <fstream>
#include <system_error>
#include <utility>

namespace anatomia::knowledge {

std::string_view to_string(KnowledgeError error) noexcept {
    constexpr auto kNames = std::to_array<std::string_view>(
        {"InvalidInput", "InvalidLog", "InvalidGraph", "HeadConflict", "StaleRevision", "Conflict",
         "Missing", "Io", "Digest", "Analysis", "Projection", "External"});
    const auto index = static_cast<std::size_t>(error);
    return index < kNames.size() ? kNames[index] : "Unknown";
}

namespace detail {

Unexpected<KnowledgeFailure> knowledge_failure(KnowledgeError code, std::string message) {
    return Unexpected{KnowledgeFailure{code, std::move(message), std::nullopt}};
}

std::string sha256_digest(std::string_view bytes) {
    return "sha256:" + lapilli::crypto::sha256_hex(bytes);
}

std::optional<std::string> read_optional(const std::filesystem::path& path) {
    // Match ENOENT only. A non-directory ancestor is a write error, not an absent file.
    std::error_code ec;
    const auto status = std::filesystem::status(path, ec);
    if (ec == std::errc::no_such_file_or_directory || (!ec && !std::filesystem::exists(status))) {
        return std::nullopt;
    }
    if (ec) throw std::filesystem::filesystem_error("read", path, ec);
    // fs/promises.readFile rejects files larger than kIoMaxLength in Node 22.
    constexpr std::size_t kIoMaxLength = 0x7fffffff;
    return lapilli::fs::read_file_or_throw(path, kIoMaxLength);
}

FileLock::FileLock(std::filesystem::path path) : path_(std::move(path)) {
    const std::ofstream lock{path_, std::ios::out | std::ios::noreplace};
    if (!lock) {
        if (std::filesystem::exists(std::filesystem::symlink_status(path_))) return;
        throw std::runtime_error("failed to create lock: " + lapilli::fs::to_utf8(path_));
    }
    acquired_ = true;
}

FileLock::~FileLock() noexcept {
    if (acquired_) {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }
}

StagingDirectory::StagingDirectory(const std::filesystem::path& root)
    : path_(root.parent_path() / (".anatomia-stage-" + lapilli::crypto::random_hex(16))) {
    if (!std::filesystem::create_directory(path_))
        throw std::runtime_error("generated stage already exists");
}

StagingDirectory::~StagingDirectory() noexcept {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
}

} // namespace detail
} // namespace anatomia::knowledge
