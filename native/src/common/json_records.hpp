#pragma once

#include "common/types.hpp"

#include <vector>

// The records of src/types.ts as JSON.stringify writes them: same keys, same order, an absent
// optional field left out and an explicit null kept.
namespace anatomia::records {
[[nodiscard]] Json encode(const AnchorId& anchor);
[[nodiscard]] Json encode(const SourceRange& range);
[[nodiscard]] Json encode(const FunctionNode& function);
[[nodiscard]] Json encode(const FileNode& file);
[[nodiscard]] Json encode(const CodeNode& node);
[[nodiscard]] Json encode(const Edge& edge);
[[nodiscard]] Json encode(const NodeFilter& filter);
[[nodiscard]] Json encode(const Predicate& predicate);
[[nodiscard]] Json encode(const Rule& rule);
[[nodiscard]] Json encode(const Violation& violation);
[[nodiscard]] Json encode(const SpecClause& clause);
[[nodiscard]] Json encode(const Link& link);
[[nodiscard]] Json encode(const NearestEntry& entry);
[[nodiscard]] Json encode(const ContextBundle& bundle);
[[nodiscard]] Json encode(const GateResult& gate);
[[nodiscard]] Json encode(const Verdict& verdict);

// "calls", "rule_conformance" and the like.
[[nodiscard]] std::string_view name(NodeKind kind);
[[nodiscard]] std::string_view name(EdgeKind kind);
[[nodiscard]] std::string_view name(RuleScope scope);
[[nodiscard]] std::string_view name(RuleSeverity severity);
[[nodiscard]] std::string_view name(ViolationSeverity severity);
[[nodiscard]] std::string_view name(LinkEvidence evidence);
[[nodiscard]] std::string_view name(GateResult::Gate gate);

template <class T>
[[nodiscard]] Json encode(const std::vector<T>& values) {
    Json list = Json::array();
    for (const auto& value : values) list.push_back(encode(value));
    return list;
}
} // namespace anatomia::records
