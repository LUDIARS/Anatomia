#pragma once

#include "knowledge/types.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <filesystem>
#include <stdexcept>

namespace anatomia::knowledge::cases {

// Read a bounded fixture in binary mode.
inline std::string read_bytes(const std::filesystem::path& path) {
    return lapilli::fs::read_file_or_throw(path, lapilli::json::JsonLimits{}.max_bytes);
}

// Fetch the Node reference data from the CTest working directory.
inline Json node_fixture() { return lapilli::json::parse(read_bytes("knowledge.json")); }

// Create a new directory without taking over existing paths.
inline std::filesystem::path create_scratch_directory() {
    auto root =
        std::filesystem::temp_directory_path() / ("knowledge-" + lapilli::crypto::random_hex(16));
    if (!std::filesystem::create_directory(root)) throw std::runtime_error("test directory exists");
    return root;
}

// Own a fresh scratch directory for one test case.
class Directory {
public:
    Directory() = default;
    Directory(const Directory&) = delete;
    Directory& operator=(const Directory&) = delete;
    ~Directory() noexcept {
        std::error_code ignored;
        std::filesystem::remove_all(root_, ignored);
    }
    // Return the root owned by this fixture.
    [[nodiscard]] const std::filesystem::path& scratch_path() const noexcept { return root_; }

private:
    std::filesystem::path root_ = create_scratch_directory();
};

} // namespace anatomia::knowledge::cases
