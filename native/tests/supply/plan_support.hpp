#pragma once
// The recorded planner run: scripts/native/dump/09-plan.mjs writes the golden file.

#include "../fs/fixture_paths.hpp"
#include "../fs/test_tree.hpp"
#include "core/analyze.hpp"
#include "supply/plan/collect.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::supply::plan_test {
using lapilli::Json;
inline constexpr std::string_view kRoot = "<root>";

inline const Json& golden() {
    static const auto data = lapilli::json::parse_strict(
        lapilli::fs::read_file_or_throw("golden/09/plan.json", lapilli::unlimited));
    return data;
}

inline std::string replaced(std::string text, std::string_view from, std::string_view to) {
    for (std::size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size())
        text.replace(at, from.size(), to);
    return text;
}

template <class T, class E>
T take(Expected<T, E> result) {
    if (!result) throw lapilli::test::Failure(std::string{result.error().message});
    return std::move(result).value();
}

template <class T>
Json nullable(const std::optional<T>& value) {
    return value ? Json(*value) : Json(nullptr);
}

// The recorded repositories in a directory of their own. Text leaves it with the recorded root.
class Workspace {
public:
    Workspace() {
        for (const auto& [id, files] : golden().at("repos").items())
            for (const auto& [path, text] : files.items())
                tree_.write(id + "/" + path, text.get<std::string>());
    }
    [[nodiscard]] const fs::test::TestTree& tree() const { return tree_; }
    [[nodiscard]] std::string path(std::string_view name) const {
        return lapilli::fs::to_utf8(tree_.file(name));
    }
    [[nodiscard]] PlanRepo analyzed(const std::string& id) const {
        core::AnalyzeOptions options;
        options.quiet = true;
        PlanRepo repo;
        repo.id = id;
        repo.repo_path = path(id);
        repo.ctx = std::make_shared<const core::AnalysisContext>(
            take(core::analyze(repo.repo_path, options)));
        return repo;
    }
    // Compare like the recorder wrote it: the same text, with the root masked.
    [[nodiscard]] std::string masked(const Json& value) const {
        auto recorded = value;
        const auto root = tree_.root();
        fs::test::mask_fixture_paths(recorded, root, kRoot);
        if (auto* message = recorded.get_ptr<std::string*>()) {
            for (const std::string_view prefix :
                 {"plan file does not match plan-v2: ", "plan file is not valid JSON: "}) {
                if (!message->starts_with(prefix)) continue;
                if (const auto path = fs::test::fixture_path(
                        std::string_view(*message).substr(prefix.size()), root, kRoot))
                    *message = std::string(prefix) + *path;
                break;
            }
        }
        return replaced(lapilli::json::stringify(recorded), root, kRoot);
    }

private:
    fs::test::TestTree tree_;
};

inline std::string text_of(const Json& value) { return lapilli::json::stringify(value); }

} // namespace anatomia::supply::plan_test
