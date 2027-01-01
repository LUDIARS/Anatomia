#include "common/json_records.hpp"

#include "common/records/fields.hpp"

namespace anatomia::records {
namespace detail {
namespace {
Json capped(std::string_view type, const NodeFilter& target, double max) {
    return {{"type", type}, {"target", Writer::convert(target)}, {"max", max}};
}

Json children(std::string_view type, const std::vector<Predicate>& items) {
    return {{"type", type}, {"children", Writer::convert(items)}};
}

struct PredicateWriter {
    Json operator()(const Predicate::EdgeForbidden& item) const {
        return {{"type", "EdgeForbidden"},
                {"from", Writer::convert(item.from)},
                {"to", Writer::convert(item.to)},
                {"kind", label(item.kind)}};
    }
    Json operator()(const Predicate::FanInCap& item) const {
        return with_kind(capped("FanInCap", item.target, item.max), item.kind);
    }
    Json operator()(const Predicate::FanOutCap& item) const {
        return with_kind(capped("FanOutCap", item.target, item.max), item.kind);
    }
    Json operator()(const Predicate::NoCycle& item) const {
        return with_kind({{"type", "NoCycle"}, {"scope", Writer::convert(item.scope)}}, item.kind);
    }
    Json operator()(const Predicate::TemplatePredicate& item) const {
        return {{"type", "TemplatePredicate"}, {"templateId", item.template_id}};
    }
    Json operator()(const Predicate::And& item) const { return children("And", item.children); }
    Json operator()(const Predicate::Or& item) const { return children("Or", item.children); }
    Json operator()(const Predicate::Not& item) const {
        return {{"type", "Not"}, {"child", item.child ? predicate(*item.child) : Json(nullptr)}};
    }

private:
    static Json with_kind(Json record, const std::optional<EdgeKind>& kind) {
        if (kind) record["kind"] = label(*kind);
        return record;
    }
};

template <class T>
T field(const Json& data, const char* key) {
    T value{};
    Reader::convert(data.at(key), value);
    return value;
}

std::optional<EdgeKind> kind_of(const Json& data) {
    return data.contains("kind") ? std::optional{field<EdgeKind>(data, "kind")} : std::nullopt;
}
} // namespace

Json predicate(const Predicate& value) { return std::visit(PredicateWriter{}, value.value); }

Predicate read_predicate(const Json& data) {
    const auto type = field<std::string>(data, "type");
    if (type == "EdgeForbidden")
        return {Predicate::EdgeForbidden{field<NodeFilter>(data, "from"),
                                         field<NodeFilter>(data, "to"),
                                         field<EdgeKind>(data, "kind")}};
    if (type == "FanInCap")
        return {Predicate::FanInCap{field<NodeFilter>(data, "target"), field<double>(data, "max"),
                                    kind_of(data)}};
    if (type == "FanOutCap")
        return {Predicate::FanOutCap{field<NodeFilter>(data, "target"), field<double>(data, "max"),
                                     kind_of(data)}};
    if (type == "NoCycle")
        return {Predicate::NoCycle{field<NodeFilter>(data, "scope"), kind_of(data)}};
    if (type == "TemplatePredicate")
        return {Predicate::TemplatePredicate{field<std::string>(data, "templateId")}};
    if (type == "Not") return {Predicate::Not{read_predicate(data.at("child"))}};
    require(type == "And" || type == "Or");
    auto items = field<std::vector<Predicate>>(data, "children");
    if (type == "And") return {Predicate::And{std::move(items)}};
    return {Predicate::Or{std::move(items)}};
}
} // namespace detail

Json encode(const AnchorId& value) { return detail::Writer::convert(value); }
Json encode(const SourceRange& value) { return detail::Writer::convert(value); }
Json encode(const FunctionNode& value) { return detail::Writer::convert(value); }
Json encode(const FileNode& value) { return detail::Writer::convert(value); }
Json encode(const CodeNode& value) { return detail::Writer::convert(value); }
Json encode(const Edge& value) { return detail::Writer::convert(value); }
Json encode(const NodeFilter& value) { return detail::Writer::convert(value); }
Json encode(const Predicate& value) { return detail::Writer::convert(value); }
Json encode(const Rule& value) { return detail::Writer::convert(value); }
Json encode(const Violation& value) { return detail::Writer::convert(value); }
Json encode(const SpecClause& value) { return detail::Writer::convert(value); }
Json encode(const Link& value) { return detail::Writer::convert(value); }
Json encode(const NearestEntry& value) { return detail::Writer::convert(value); }
Json encode(const ContextBundle& value) { return detail::Writer::convert(value); }
Json encode(const GateResult& value) { return detail::Writer::convert(value); }
Json encode(const Verdict& value) { return detail::Writer::convert(value); }

std::string_view name(NodeKind value) { return detail::label(value); }
std::string_view name(EdgeKind value) { return detail::label(value); }
std::string_view name(RuleScope value) { return detail::label(value); }
std::string_view name(RuleSeverity value) { return detail::label(value); }
std::string_view name(ViolationSeverity value) { return detail::label(value); }
std::string_view name(LinkEvidence value) { return detail::label(value); }
std::string_view name(GateResult::Gate value) { return detail::label(value); }
} // namespace anatomia::records
