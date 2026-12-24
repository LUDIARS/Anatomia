// Domain: static-anatomy
#include "decode.hpp"
#include "fields.hpp"

namespace anatomia::tests::context::detail {
namespace {

core::DomainRole role(const Json& value) {
    using enum core::DomainRole;
    return choice<core::DomainRole>(value, {{"semantic", Semantic}, {"policy", Policy}});
}

Violation violation(const Json& value) {
    using enum ViolationSeverity;
    return {.rule_id = text(value.at("ruleId")),
            .anchors = array_of(anchor)(value.at("anchors")),
            .evidence = text(value.at("evidence")),
            .severity = choice<ViolationSeverity>(
                value.at("severity"), {{"error", Error}, {"warning", Warning}, {"info", Info}})};
}

NodeFilter filter(const Json& value) {
    return {.kind = optional(value, "kind", node_kind),
            .name_pattern = optional(value, "namePattern", text),
            .signature_shape_pattern = optional(value, "signatureShapePattern", text),
            .path_pattern = optional(value, "pathPattern", text),
            .tags = optional(value, "tags", array_of(text))};
}

// Recursion is bounded by the nesting limit in lapilli::json::parse_strict.
Predicate predicate(const Json& value) {
    const auto type = text(value.at("type"));
    if (type == "And") return Predicate{Predicate::And{array_of(predicate)(value.at("children"))}};
    if (type == "Or") return Predicate{Predicate::Or{array_of(predicate)(value.at("children"))}};
    if (type == "Not") return Predicate{Predicate::Not{predicate(value.at("child"))}};
    if (type == "TemplatePredicate") {
        return Predicate{Predicate::TemplatePredicate{text(value.at("templateId"))}};
    }
    if (type == "EdgeForbidden") {
        return Predicate{Predicate::EdgeForbidden{.from = filter(value.at("from")),
                                                  .to = filter(value.at("to")),
                                                  .kind = edge_kind(value.at("kind"))}};
    }
    const auto kind = optional(value, "kind", edge_kind);
    if (type == "NoCycle") {
        return Predicate{Predicate::NoCycle{.scope = filter(value.at("scope")), .kind = kind}};
    }
    const auto target = filter(value.at("target"));
    const auto max = number(value.at("max"));
    if (type == "FanInCap") {
        return Predicate{Predicate::FanInCap{.target = target, .max = max, .kind = kind}};
    }
    require(type == "FanOutCap");
    return Predicate{Predicate::FanOutCap{.target = target, .max = max, .kind = kind}};
}

} // namespace

core::DetectionResult detection(const Json& value) {
    return {.domain = text(value.at("domain")),
            .role = optional(value, "role", role),
            .description = optional(value, "description", text),
            .implementors = array_of(anchor)(value.at("implementors")),
            .violations = array_of(violation)(value.at("violations")),
            .conforms = boolean(value.at("conforms"))};
}

Rule rule(const Json& value) {
    using enum RuleScope;
    using enum RuleSeverity;
    return {
        .id = text(value.at("id")),
        .scope = choice<RuleScope>(value.at("scope"), {{"global", Global}, {"domain", Domain}}),
        .description = text(value.at("description")),
        .predicate = predicate(value.at("predicate")),
        .severity = choice<RuleSeverity>(value.at("severity"), {{"block", Block}, {"warn", Warn}})};
}

} // namespace anatomia::tests::context::detail
