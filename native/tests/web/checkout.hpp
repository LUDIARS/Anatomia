#pragma once

#include "fs/test_tree.hpp"

#include <lapilli/json.hpp>

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

namespace anatomia::web::test {

// A temporary working directory, so recorded repositories keep their relative names.
class Checkout {
public:
    Checkout() { std::filesystem::current_path(tree_.root()); }
    ~Checkout() noexcept {
        std::error_code error;
        std::filesystem::current_path(previous_, error);
    }
    Checkout(const Checkout&) = delete;
    Checkout& operator=(const Checkout&) = delete;
    Checkout(Checkout&&) = delete;
    Checkout& operator=(Checkout&&) = delete;

    // The recorder changes into its own directory, which has no links either.
    [[nodiscard]] static std::string root() {
        return lapilli::fs::to_utf8(std::filesystem::current_path());
    }
    void write(std::string_view name, std::string_view bytes) const { tree_.write(name, bytes); }
    // Restore a recorded object of path to text beneath one directory.
    void write_all(std::string_view directory, const lapilli::Json& files) const {
        for (const auto& [name, text] : files.items())
            write(std::string(directory) + "/" + name, text.get<std::string>());
    }

private:
    fs::test::TestTree tree_;
    std::filesystem::path previous_ = std::filesystem::current_path();
};

// Replace every occurrence, as the recorder does for its temporary directory.
[[nodiscard]] inline std::string replace_all(std::string text, std::string_view from,
                                             std::string_view to) {
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
    return text;
}

} // namespace anatomia::web::test
