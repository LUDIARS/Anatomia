#include "code_symbol.hpp"

#include "common/js/node_path.hpp"
#include "common/js/text.hpp"
#include "generation.hpp"
#include "knowledge/base/identity.hpp"
#include "persistence.hpp"

#include <algorithm>
#include <utility>

namespace anatomia::knowledge {
namespace {
#ifdef _WIN32
namespace paths = node_path::win32;
#else
namespace paths = node_path::posix;
#endif

// Keep diagnostic conversion at the boundary of each JS-compatible operation.
KnowledgeResult<std::string> relative_source_path(std::string_view root, std::string_view file) {
    auto path = paths::relative(root, file);
    if (!path)
        return detail::knowledge_failure(KnowledgeError::Io,
                                         std::string{node_path::to_string(path.error())});
    std::ranges::replace(*path, '\\', '/');
    return std::move(*path);
}

KnowledgeResult<std::string> lowercase_extension(std::string_view path) {
    auto extension = js::to_lower(paths::extname(path));
    if (!extension)
        return detail::knowledge_failure(KnowledgeError::Analysis,
                                         std::string{js::to_string(extension.error())});
    return std::move(*extension);
}
} // namespace

KnowledgeResult<AnalyzedCodeSymbolEvidence> describe_code_symbol(std::string_view project_id,
                                                                 std::string_view project_root,
                                                                 const CodeSymbolSource& node,
                                                                 std::string_view source_revision) {
    if (!node.id || node.id->value.empty()) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                         "analyzed function has no anchor: " + node.name);
    }
    auto path = relative_source_path(project_root, node.source_range.file_path);
    if (!path) return Unexpected{path.error()};
    auto extension = lowercase_extension(*path);
    if (!extension) return Unexpected{extension.error()};
    auto result =
        detail::symbol_metadata(node, std::move(*path), std::move(*extension), source_revision);
    if (!result) return result;
    auto id = code_symbol_entity_id(project_id, result->language, result->signature_shape,
                                    result->source_path);
    if (!id)
        return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                         std::string{to_string(id.error())});
    result->symbol_id = std::move(*id);
    return result;
}
} // namespace anatomia::knowledge
