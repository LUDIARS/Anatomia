// @spec feature: ブランチ差分解析（branch diff）
#include "branch/json.hpp"

#include <span>
#include <string_view>
#include <utility>

namespace anatomia::branch {
namespace {
Json rows(std::span<const BranchDiffFn> functions) {
    auto result = Json::array();
    for (const auto& fn : functions)
        result.push_back({{"anchor", fn.anchor ? Json(*fn.anchor) : Json(nullptr)},
                          {"name", fn.name},
                          {"line", fn.line}});
    return result;
}

std::string_view status_name(FileChangeStatus status) {
    switch (status) {
        case FileChangeStatus::Added: return "added";
        case FileChangeStatus::Deleted: return "deleted";
        case FileChangeStatus::Modified: return "modified";
    }
    return {};
}

void put(Json& object, std::string_view key, const OptionalNullable<std::string>& value) {
    if (const auto* text = std::get_if<std::string>(&value))
        object[key] = *text;
    else if (std::holds_alternative<std::nullptr_t>(value))
        object[key] = nullptr;
}
} // namespace

Json to_json(const BranchDiff& diff) {
    Json result{{"available", diff.available}};
    if (diff.reason) result["reason"] = *diff.reason;
    if (diff.base) result["base"] = *diff.base;
    if (diff.merge_base) result["mergeBase"] = *diff.merge_base;
    put(result, "branch", diff.branch);
    put(result, "head", diff.head);
    result["generatedAt"] = diff.generated_at;
    auto files = Json::array();
    for (const auto& file : diff.files)
        files.push_back({{"path", file.path},
                         {"status", status_name(file.status)},
                         {"added", rows(file.added)},
                         {"changed", rows(file.changed)},
                         {"removed", rows(file.removed)}});
    result["files"] = std::move(files);
    result["anchors"] = {{"added", diff.anchors.added},
                         {"changed", diff.anchors.changed},
                         {"all", diff.anchors.all}};
    result["summary"] = {{"filesChanged", diff.summary.files_changed},
                         {"functionsAdded", diff.summary.functions_added},
                         {"functionsChanged", diff.summary.functions_changed},
                         {"functionsRemoved", diff.summary.functions_removed}};
    return result;
}
} // namespace anatomia::branch
