#pragma once

#include "fs/repo_path.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace anatomia::fs::test {

/** Own a freshly created directory outside the working tree for one test. */
class TestTree {
public:
    // Require exclusive creation before this fixture takes ownership.
    TestTree() {
        const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() / ("anatomia-fs-" + std::to_string(tick));
        LAPILLI_CHECK(std::filesystem::create_directory(path_));
    }
    TestTree(const TestTree&) = delete;
    TestTree& operator=(const TestTree&) = delete;
    ~TestTree() noexcept {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    // Return the native UTF-8 directory name for the resolver under test.
    [[nodiscard]] std::string root() const { return lapilli::fs::to_utf8(path_); }
    // Locate one fixture relative to the temporary checkout.
    [[nodiscard]] std::filesystem::path file(std::string_view name) const {
        return path_ / lapilli::fs::from_utf8(name);
    }
    // Populate a fixture and create its parent directories.
    void write(std::string_view name, std::string_view bytes = "x") const {
        lapilli::fs::write_file(file(name), bytes);
    }
    // Convert absolute paths to sorted repository identities for comparison.
    [[nodiscard]] std::vector<std::string> relative(std::vector<std::string> files) const {
        for (auto& path : files) path = to_repo_relative(path, root());
        std::ranges::sort(files);
        return files;
    }

private:
    std::filesystem::path path_;
};

} // namespace anatomia::fs::test
