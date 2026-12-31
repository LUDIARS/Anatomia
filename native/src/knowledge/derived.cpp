#include "derived.hpp"

#include "common/js/text.hpp"
#include "log_record.hpp"

#include <stdexcept>

namespace anatomia::knowledge::detail {
bool precedes_id(std::string_view first, std::string_view second) {
    const auto cmp = js::locale_compare(first, second);
    if (!cmp) throw std::runtime_error(std::string{js::to_string(cmp.error())});
    return *cmp < 0;
}
KnowledgeNode derived_symbol(std::string_view owner, const AnalyzedCodeSymbolEvidence& item) {
    Json data = {{"symbolId", item.symbol_id},
                 {"anchorId", item.anchor_id},
                 {"language", item.language},
                 {"qualifiedName", item.qualified_name},
                 {"sourcePath", item.source_path},
                 {"startLine", item.start_line},
                 {"endLine", item.end_line},
                 {"signature", item.signature},
                 {"signatureShape", item.signature_shape},
                 {"sourceRevision", item.source_revision},
                 {"contentFingerprint", item.content_fingerprint},
                 {"derivedOwner", owner}};
    return {item.symbol_id,
            KnowledgeNodeKind::CodeSymbol,
            std::nullopt,
            {item.source_revision, item.content_fingerprint, item.source_path,
             SourceLines{item.start_line, item.end_line}},
            std::move(data)};
}
KnowledgeEdge derived_edge(std::string_view owner, KnowledgeEdgeKind kind, const std::string& from,
                           const std::string& to, Json evidence) {
    const auto name = kEdgeRules.at(static_cast<std::size_t>(kind)).name;
    evidence["derivedOwner"] = owner;
    return {std::string{name} + ":" + from + "->" + to, kind, from, to, std::move(evidence)};
}
} // namespace anatomia::knowledge::detail
