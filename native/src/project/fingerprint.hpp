#pragma once

#include "project/manager.hpp"

#include <filesystem>
#include <map>
#include <span>

namespace anatomia::project {
// Thread-safety: thread-compatible. Each project manager owns its own memoized stat results.
class Fingerprints {
public:
    // Include Unity settings and deduplicate source paths also reached from configuration roots.
    [[nodiscard]] ProjectResult<std::string> compute_fingerprint(
        std::string_view root,
        std::span<const std::string> config_dirs = std::span<const std::string>{},
        std::span<const std::string> exclude_dirs = std::span<const std::string>{});
    void reset_fingerprint_memo() { memo_.clear(); }

private:
    struct Entry {
        std::uintmax_t size;
        std::filesystem::file_time_type modified;
        std::string hash;
    };
    [[nodiscard]] ProjectResult<std::optional<std::string>> content_hash(const std::string& file);
    std::map<std::string, Entry> memo_;
};
} // namespace anatomia::project
