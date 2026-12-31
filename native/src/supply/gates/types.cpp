#include "supply/gates/types.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <iterator>

namespace anatomia::supply {
namespace {
constexpr std::string_view kTestsFolder = "__tests__";

bool is_separator(char value) { return value == '/' || value == '\\'; }

// The folder itself has to match, so the text around the name decides.
bool in_tests_folder(std::string_view path) {
    for (auto at = path.find(kTestsFolder); at != std::string_view::npos;
         at = path.find(kTestsFolder, at + 1)) {
        const auto end = at + kTestsFolder.size();
        if ((at == 0 || is_separator(path[at - 1])) &&
            (end == path.size() || is_separator(path[end])))
            return true;
    }
    return false;
}
} // namespace

std::vector<AnchorId> changed_anchors(const DiffInput& input) {
    std::vector<AnchorId> out;
    for (const auto& function : input.changed)
        if (function.id) out.push_back(*function.id);
    return out;
}

bool is_test_file_path(std::string_view file_path) {
    std::string path{file_path};
    std::ranges::transform(path, path.begin(), [](char value) {
        return value >= 'A' && value <= 'Z' ? static_cast<char>(value - 'A' + 'a') : value;
    });
    if (in_tests_folder(path)) return true;
    // `.test.` or `.spec.` counts only in the last segment, with something behind it.
    const std::string_view name = std::string_view{path}.substr(path.find_last_of("/\\") + 1);
    for (const std::string_view marker : {".test.", ".spec."})
        if (const auto at = name.find(marker);
            at != std::string_view::npos && at + marker.size() < name.size())
            return true;
    return false;
}

std::vector<FunctionNode> production_changed(const DiffInput& input) {
    std::vector<FunctionNode> out;
    std::ranges::copy_if(input.changed, std::back_inserter(out), [](const FunctionNode& function) {
        return !is_test_file_path(function.source_range.file_path);
    });
    return out;
}

} // namespace anatomia::supply
