// @spec verify — 5 ゲート検証パイプライン
// @spec 着地点のみ（where）
#include "../obs/support.hpp"
#include "cli/registry.hpp"
#include "common/environment.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace {
using lapilli::Json;

constexpr std::string_view kRoot = "<root>";

std::string replaced(std::string text, std::string_view from, std::string_view to) {
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
    return text;
}

std::string masked_root(std::string text, const std::string& root) {
    const auto quoted = lapilli::json::stringify(Json(root));
    text = replaced(std::move(text), quoted.substr(1, quoted.size() - 2), kRoot);
    return replaced(std::move(text), root, kRoot);
}

// The repository, plans and diffs which the generator wrote for the Node version.
class Workspace {
public:
    explicit Workspace(const Json& data) {
        const auto& files = data.at("files");
        for (const auto& [name, body] : files.items()) {
            auto replacement = root();
            if (name == "home/projects.json") {
                const auto quoted = lapilli::json::stringify(Json(replacement));
                replacement = quoted.substr(1, quoted.size() - 2);
            }
            write(name, replaced(body.get<std::string>(), kRoot, replacement));
        }
        const auto& binary = data.at("binary");
        for (const auto& [name, bytes] : binary.items()) {
            std::string body;
            for (const auto& byte : bytes) body.push_back(static_cast<char>(byte.get<int>()));
            write(name, body);
        }
        // The newest saved plan is the one that a bare --plan selects.
        save_plan("good", "1111111111111111", std::chrono::hours{2});
        save_plan("covered", "2222222222222222", std::chrono::hours{1});
        anatomia::obs::test::set_env("ANATOMIA_HOME", root() + "/home");
        anatomia::obs::test::set_env("VESTIGIUM_LOGS_DIR", root() + "/logs");
    }

    [[nodiscard]] std::string root() const { return lapilli::fs::to_utf8(scratch_.root); }

private:
    void write(const std::string& name, std::string_view body) const {
        const auto file = scratch_.root / lapilli::fs::from_utf8(name);
        std::filesystem::create_directories(file.parent_path());
        lapilli::fs::write_file_atomic(file, body);
    }

    void save_plan(const std::string& name, const std::string& hash, std::chrono::hours age) const {
        const auto body = lapilli::fs::read_file_or_throw(
            scratch_.root / "plans" / (name + ".json"), lapilli::unlimited);
        const auto target = "shop/.anatomia/plan/" + hash + ".json";
        write(target, body);
        std::filesystem::last_write_time(scratch_.root / target,
                                         std::filesystem::file_time_type::clock::now() - age);
    }

    anatomia::obs::test::Scratch scratch_;
};
} // namespace

LAPILLI_TEST("verify, context and where answer with the output and exit code of Node") {
    const auto committed = lapilli::json::parse_strict(
        lapilli::fs::read_file_or_throw("golden/09/commands.json", lapilli::unlimited));
    const auto host = anatomia::read_environment_variable("ANATOMIA_SUPPLY_FIXTURE_ORACLE");
    const auto data = host ? lapilli::json::parse_strict(lapilli::fs::read_file_or_throw(
                                 lapilli::fs::from_utf8(*host), lapilli::unlimited))
                           : committed;
    const auto& cases = committed.at("recorded");
    const auto& recorded = data.at("recorded");
    LAPILLI_CHECK_EQ(recorded.size(), cases.size());
    for (std::size_t i = 0; i != cases.size(); ++i) {
        LAPILLI_CHECK_EQ(recorded.at(i).at("argv"), cases.at(i).at("argv"));
        LAPILLI_CHECK_EQ(recorded.at(i).contains("error"), cases.at(i).contains("error"));
        if (cases.at(i).contains("exitCode"))
            LAPILLI_CHECK_EQ(recorded.at(i).at("exitCode"), cases.at(i).at("exitCode"));
    }
    const Workspace workspace{data};
    for (const auto& sample : data.at("recorded")) {
        std::vector<std::string> words;
        for (const auto& word : sample.at("argv"))
            words.push_back(replaced(word.get<std::string>(), kRoot, workspace.root()));
        const std::vector<std::string_view> args(words.begin(), words.end());
        const auto result = anatomia::cli::run(args);
        const auto name = lapilli::json::stringify(sample.at("argv")) + "\n";
        if (sample.contains("error")) {
            LAPILLI_CHECK(!result.has_value());
            LAPILLI_CHECK_EQ(name + masked_root(result.error().message, workspace.root()),
                             name + sample.at("error").get<std::string>());
            LAPILLI_CHECK_EQ(result.error().exit_code, 1);
            continue;
        }
        LAPILLI_CHECK_EQ(result ? std::string{} : name + result.error().message, std::string{});
        LAPILLI_CHECK_EQ(name + masked_root(result->output, workspace.root()),
                         name + sample.at("output").get<std::string>());
        LAPILLI_CHECK_EQ(result->exit_code, sample.at("exitCode").get<int>());
    }
}
