#pragma once

#include "dag/hash.hpp"
#include "fs/test_tree.hpp"

#include <filesystem>
#include <sstream>
#include <string>
#include <system_error>

namespace anatomia::fs::test {

/**
 * A temporary copy of the analyzed fixtures, which becomes the current directory. Each file is
 * checked against its recorded digest. The test has to start in the repository root.
 */
struct Checkout {
    TestTree tree;
    std::filesystem::path previous = std::filesystem::current_path();

    // Restore all original bytes before changing directories.
    Checkout() {
        std::istringstream rows{
            lapilli::fs::read_file_or_throw("native/tests/fixtures/SHA256SUMS", 65536)};
        std::string digest;
        std::string path;
        std::size_t count = 0;
        while (rows >> digest >> path) {
            LAPILLI_CHECK(path.starts_with("native/tests/fixtures/") && !path.contains(".."));
            const auto bytes = lapilli::fs::read_file_or_throw(path + ".fixture", 1U << 20);
            LAPILLI_CHECK_EQ(dag::sha256_hex(bytes).value(), digest);
            tree.write(path, bytes);
            ++count;
        }
        LAPILLI_CHECK_EQ(count, 42U);
        std::filesystem::current_path(tree.root());
    }
    ~Checkout() noexcept {
        std::error_code ec;
        std::filesystem::current_path(previous, ec);
    }
    Checkout(const Checkout&) = delete;
    Checkout& operator=(const Checkout&) = delete;
};

} // namespace anatomia::fs::test
