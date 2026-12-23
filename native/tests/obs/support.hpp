#pragma once

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace anatomia::obs::test {

// Load the Node-generated examples shared by usage, logging and cost tests.
inline lapilli::Json reference() {
    return lapilli::json::parse(
        lapilli::fs::read_file_or_throw("tests/golden/01/obs.json", 1U << 20));
}

// These test executables have private process environments.
inline void set_env(const char* key, const std::string& value) {
#ifdef _WIN32
    LAPILLI_CHECK_EQ(::_putenv_s(key, value.c_str()), 0);
#else
    LAPILLI_CHECK_EQ(::setenv(key, value.c_str(), 1), 0);
#endif
}

// Own one temporary log directory and clean it up even if a check fails.
struct Scratch {
    const std::filesystem::path root;

    // Claim a fresh directory before allowing retention tests to write or delete files.
    Scratch()
        : root(std::filesystem::temp_directory_path() /
               ("anatomia-observations-" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        LAPILLI_CHECK(std::filesystem::create_directory(root));
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
    ~Scratch() noexcept {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }
};
} // namespace anatomia::obs::test
