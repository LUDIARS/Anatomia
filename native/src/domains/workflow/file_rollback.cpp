#include "domains/workflow/file_rollback.hpp"

#include <lapilli/fs.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <set>

namespace anatomia::domains {
std::string_view to_string(WorkflowError error) noexcept {
    constexpr auto kNames = std::to_array<std::string_view>(
        {"InvalidInput", "Io", "Digest", "Model", "Cache", "Conflict"});
    const auto index = static_cast<std::size_t>(error);
    return index < kNames.size() ? kNames[index] : "Unknown";
}
namespace detail {
namespace {
namespace fs = std::filesystem;
struct Image {
    fs::path path;
    std::optional<std::string> bytes;
};
Image capture(const std::string& name) {
    auto path = lapilli::fs::from_utf8(name);
    std::error_code ec;
    const auto status = fs::status(path, ec);
    if (ec == std::errc::no_such_file_or_directory || (!ec && !fs::exists(status)))
        return {path, {}};
    if (ec) throw fs::filesystem_error("read", path, ec);
    constexpr std::size_t kNodeLimit = 0x7fffffff;
    return {path, lapilli::fs::read_file_or_throw(path, kNodeLimit)};
}
void restore(const Image& image) {
    if (image.bytes)
        lapilli::fs::write_file(image.path, *image.bytes);
    else {
        if (fs::is_directory(fs::symlink_status(image.path)))
            throw fs::filesystem_error("unlink", image.path,
                                       std::make_error_code(std::errc::is_a_directory));
        fs::remove(image.path);
    }
}
WorkflowFailure restored_error(const WorkflowFailure& failure, const std::vector<Image>& images) {
    FileRollbackError combined;
    if (const auto* cause = std::get_if<WorkflowCause>(&failure))
        combined.operation_error = *cause;
    else
        combined = std::get<FileRollbackError>(failure);
    for (auto it = images.rbegin(); it != images.rend(); ++it) {
        try {
            restore(*it);
        } catch (const std::exception& ex) {
            combined.restore_errors.push_back({WorkflowError::Io, ex.what()});
        }
    }
    if (combined.restore_errors.empty()) return failure;
    return combined;
}
} // namespace
WorkflowResult<std::monostate> attempt(const Mutation& task) {
    try {
        return task();
    } catch (const std::exception& ex) {
        return Unexpected{
            WorkflowFailure{WorkflowCause{WorkflowDiagnostic{WorkflowError::Io, ex.what()}}}};
    }
}
WorkflowResult<std::monostate> rollback_guard(std::span<const std::string> paths,
                                              const Mutation& task) {
    return attempt([&]() -> WorkflowResult<std::monostate> {
        std::vector<Image> images;
        std::set<std::string> seen;
        for (const auto& path : paths)
            if (seen.insert(path).second) images.push_back(capture(path));
        const auto status = attempt(task);
        if (!status) return Unexpected{restored_error(status.error(), images)};
        return std::monostate{};
    });
}
} // namespace detail
} // namespace anatomia::domains
