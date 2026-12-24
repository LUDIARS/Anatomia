#pragma once

#include "artifact_writer.hpp"
#include "code_symbol.hpp"

#include <functional>

namespace anatomia::knowledge::detail {

// The same pipeline accepts recorded Node collation results when replaying a fixture.
using PathLess = std::function<bool(std::string_view, std::string_view)>;
// Stage and publish the full set using a stable path order.
[[nodiscard]] KnowledgeResult<GeneratedWriteResult> publish(const GeneratedWriteRequest& request,
                                                            const PathLess& less);

// Produce the evidence used as input to the shared identity resolver.
[[nodiscard]] KnowledgeResult<AnalyzedCodeSymbolEvidence> symbol_metadata(
    const CodeSymbolSource& node, std::string source_path, std::string extension,
    std::string_view source_revision);

} // namespace anatomia::knowledge::detail
