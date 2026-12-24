#include "generation.hpp"
#include "persistence.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace anatomia::knowledge::detail {
namespace {

std::string source_language(std::string extension) {
    constexpr auto kCpp =
        std::to_array<std::string_view>({".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx"});
    if (extension == ".cs") return "c_sharp";
    if (extension == ".tsx") return "tsx";
    if (extension == ".ts") return "typescript";
    if (std::ranges::find(kCpp, extension) != kCpp.end()) return "cpp";
    if (extension.starts_with('.')) extension.erase(0, 1);
    return extension.empty() ? "unknown" : extension;
}

} // namespace

KnowledgeResult<AnalyzedCodeSymbolEvidence> symbol_metadata(const CodeSymbolSource& node,
                                                            std::string source_path,
                                                            std::string extension,
                                                            std::string_view source_revision) {
    if (!node.id || node.id->value.empty()) {
        return knowledge_failure(KnowledgeError::InvalidInput,
                                 "analyzed function has no anchor: " + node.name);
    }
    AnalyzedCodeSymbolEvidence evidence;
    evidence.anchor_id = node.id->value;
    evidence.language = source_language(std::move(extension));
    evidence.qualified_name = node.name;
    evidence.source_path = std::move(source_path);
    evidence.start_line = node.source_range.start.line;
    evidence.end_line = node.source_range.end.line;
    evidence.signature = node.signature.value_or(node.signature_shape.value_or(node.name));
    evidence.signature_shape = node.signature_shape.value_or(evidence.signature);
    evidence.source_revision = source_revision;
    evidence.content_fingerprint = "anchor:" + evidence.anchor_id;
    return evidence;
}

} // namespace anatomia::knowledge::detail
