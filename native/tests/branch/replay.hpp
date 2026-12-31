#pragma once

#include "common/js/node_path.hpp"
#include "fs/test_tree.hpp"

#include <lapilli/json.hpp>
#include <lapilli/process.hpp>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace anatomia::branch::test {

inline void replace(std::string& text, std::string_view from, std::string_view to) {
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
}

// Repeat the recorded writes, removals and git commands of one case. The directory carries the
// name that the generator used, because it becomes the project id.
inline std::string replay(const fs::test::TestTree& tree, const lapilli::Json& golden,
                          std::size_t index) {
    const auto name = "branch-" + std::to_string(index);
    LAPILLI_CHECK(std::filesystem::create_directory(tree.file(name)));
    for (const auto& step : golden.at("cases").at(index).at("steps")) {
        if (step.contains("write"))
            for (const auto& [path, bytes] : step.at("write").items())
                tree.write(name + "/" + path, bytes.get<std::string>());
        if (step.contains("remove"))
            LAPILLI_CHECK(std::filesystem::remove(
                tree.file(name + "/" + step.at("remove").get<std::string>())));
        if (!step.contains("git")) continue;
        lapilli::process::Spec spec;
        spec.argv = {"git"};
        for (const auto& word : step.at("git")) spec.argv.push_back(word.get<std::string>());
        spec.cwd = tree.file(name);
        for (const auto& [key, value] : golden.at("env").items())
            spec.env.emplace_back(key, value.get<std::string>());
        const auto result = lapilli::process::run(spec);
        LAPILLI_CHECK_EQ(result.err, std::string{});
        LAPILLI_CHECK(result.ok());
    }
    return node_path::posix::join(tree.root(), name);
}

} // namespace anatomia::branch::test
