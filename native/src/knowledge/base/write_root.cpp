#include "knowledge/base/write_root.hpp"

#include "common/js/node_path.hpp"
#include "common/js/text.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <filesystem>
#include <set>
#include <stdexcept>
namespace anatomia::knowledge {
namespace {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif
using Result = Expected<std::string, WriteRootDiagnostic>;
std::string checked_path(Expected<std::string, node_path::PathError> value) {
    if (!value) throw std::runtime_error(std::string(node_path::to_string(value.error())));
    return std::move(*value);
}
std::string canonical_path(std::string_view input) {
    const auto absolute = checked_path(path::resolve(input));
    const auto file = lapilli::fs::from_utf8(absolute);
    std::error_code error;
    return std::filesystem::exists(file, error)
               ? lapilli::fs::to_utf8(std::filesystem::canonical(file))
               : absolute;
}
bool inside_project(std::string_view root, std::string_view candidate) {
    const auto child = checked_path(path::relative(root, candidate));
    return !child.starts_with("..") && !path::is_absolute(child);
}
Result validate_root(std::string_view root, std::string_view candidate) {
    const auto resolved = canonical_path(candidate);
    if (!inside_project(root, resolved))
        return Unexpected(WriteRootDiagnostic{
            WriteRootError::OutsideProject,
            std::string(to_string(WriteRootError::OutsideProject)) + ": " + resolved});
    return resolved;
}
// Deduplicate canonical in-project directories whose basename is spec.
std::set<std::string> eligible_roots(const std::string& root,
                                     const KnowledgeWriteRootInput& project) {
    std::set<std::string> candidates;
    if (project.spec_dirs)
        for (const auto& dir : *project.spec_dirs) {
            const auto candidate = canonical_path(dir);
            if (!inside_project(root, candidate)) continue;
            const auto name = js::to_lower(path::basename(candidate));
            if (!name) throw std::runtime_error(std::string(js::to_string(name.error())));
            if (*name == "spec") candidates.insert(candidate);
        }
    return candidates;
}
} // namespace
std::string_view to_string(WriteRootError error) noexcept {
    switch (error) {
        case WriteRootError::OutsideProject:
            return "knowledgeWriteRoot must be inside project root";
        case WriteRootError::Ambiguous:
            return "knowledgeWriteRoot is ambiguous; configure one explicit write root";
        case WriteRootError::Unavailable:
            return "knowledgeWriteRoot is not configured and <project>/spec is unavailable";
        case WriteRootError::Canonicalization: return "canonicalization failed";
    }
    return {};
}
Expected<std::string, WriteRootDiagnostic> resolve_knowledge_write_root(
    const KnowledgeWriteRootInput& project) noexcept {
    try {
        const auto root = canonical_path(project.root_path);
        if (project.knowledge_write_root &&
            !lapilli::text::js_trim(*project.knowledge_write_root).empty())
            return validate_root(root, *project.knowledge_write_root);
        const auto conventional = checked_path(path::resolve(project.root_path, "spec"));
        std::error_code error;
        if (std::filesystem::exists(lapilli::fs::from_utf8(conventional), error))
            return validate_root(root, conventional);
        const auto candidates = eligible_roots(root, project);
        if (candidates.size() == 1) return validate_root(root, *candidates.begin());
        const auto reason =
            candidates.empty() ? WriteRootError::Unavailable : WriteRootError::Ambiguous;
        return Unexpected(WriteRootDiagnostic{reason, std::string(to_string(reason))});
    } catch (const std::exception& error) {
        return Unexpected(WriteRootDiagnostic{WriteRootError::Canonicalization, error.what()});
    }
}
} // namespace anatomia::knowledge
