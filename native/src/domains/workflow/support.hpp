#pragma once
#include "domains/authoring/document.hpp"
#include "domains/workflow/error.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>

namespace anatomia::domains::workflow {
[[nodiscard]] std::string escaped(std::string_view input);
using Names = std::vector<std::string>;
using Definitions = std::vector<EditableDomainDef>;
// Wrap typed conflicts without erasing the dimensions and snapshot ids.
inline Unexpected<WorkflowFailure> reject(WorkflowCause cause) {
    return Unexpected{WorkflowFailure{std::move(cause)}};
}
inline Unexpected<WorkflowFailure> failure(std::string text,
                                           WorkflowError code = WorkflowError::InvalidInput) {
    return reject(WorkflowDiagnostic{code, std::move(text)});
}
template <class T>
WorkflowResult<T> authored(AuthoringResult<T> item) {
    if (!item)
        return failure(item.error().message, item.error().code == AuthoringError::Io
                                                 ? WorkflowError::Io
                                                 : WorkflowError::InvalidInput);
    return std::move(*item);
}
inline std::string join(std::string_view root, std::string_view child) {
    return lapilli::fs::to_utf8(
        (lapilli::fs::from_utf8(root) / lapilli::fs::from_utf8(child)).lexically_normal());
}
inline std::string joined(const Names& values, std::string_view separator) {
    std::string result;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i) result += separator;
        result += values.at(i);
    }
    return result;
}
inline bool blank(std::string_view value) { return lapilli::text::js_trim(value).empty(); }
// Persist the complete set of potential write targets, including array documents.
[[nodiscard]] WorkflowResult<Names> targets(std::string_view repo, std::string_view dir,
                                            std::span<const EditableDomainDef> definitions,
                                            Names paths);
} // namespace anatomia::domains::workflow
