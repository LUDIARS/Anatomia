// @spec verify — 5 ゲート検証パイプライン
#include "supply/gates/convention_drift.hpp"

#include "supply/gates/findings.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <string>
#include <utility>

namespace anatomia::supply {
namespace {
constexpr std::string_view kLower = "abcdefghijklmnopqrstuvwxyz0123456789";
constexpr std::string_view kAlnum =
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

bool upper(char c) { return c >= 'A' && c <= 'Z'; }
bool lower(char c) { return c >= 'a' && c <= 'z'; }

// One or more lowercase words, each after a single underscore.
bool snake_case(std::string_view name) {
    std::size_t words = 0;
    for (;;) {
        const auto end = name.find('_');
        const auto word = name.substr(0, end);
        if (word.empty() || word.find_first_not_of(kLower) != std::string_view::npos) return false;
        ++words;
        if (end == std::string_view::npos) return words > 1;
        name.remove_prefix(end + 1);
    }
}

std::string_view style_name(detail::CaseStyle style) {
    switch (style) {
        case detail::CaseStyle::Camel: return "camel";
        case detail::CaseStyle::Pascal: return "pascal";
        case detail::CaseStyle::Snake: return "snake";
        case detail::CaseStyle::Word: return "word";
        case detail::CaseStyle::Other: return "other";
    }
    return {};
}

std::string_view trailing_word(std::string_view name) {
    const auto last = name.find_last_not_of(kLower);
    if (last == std::string_view::npos) return {};
    if (upper(name[last])) return name.substr(last);
    return name[last] == '_' ? name.substr(last + 1) : std::string_view{};
}

// The language names a constructor after its type, so the name says nothing about the local style.
bool constructor(const FunctionNode& function) {
    if (!function.enclosing_type) return false;
    const std::string_view type = *function.enclosing_type;
    const auto scope = type.rfind("::");
    return type.substr(scope == std::string_view::npos ? 0 : scope + 2) == function.name;
}

// JSX mandates the casing of components in the same way.
bool mandated(const FunctionNode& function) {
    return detail::is_jsx_component(function.name, function.source_range.file_path) ||
           constructor(function);
}

bool fits(std::string_view style, std::string_view dominant) {
    if (style == dominant || style == "other") return true;
    if (style == "word") return dominant != "pascal";
    // Siblings which are all single words only rule PascalCase out.
    return dominant == "word" && style != "pascal";
}

struct Convention {
    std::optional<std::string> style;
    std::optional<std::string> suffix;
};

// Mandated names are left out unless nothing else is there.
Convention convention_of(const std::vector<const FunctionNode*>& siblings) {
    std::vector<std::string> names;
    for (const auto* sibling : siblings)
        if (!mandated(*sibling)) names.push_back(sibling->name);
    if (names.empty())
        for (const auto* sibling : siblings) names.push_back(sibling->name);
    std::vector<std::string> styles;
    for (const auto& name : names) styles.emplace_back(style_name(detail::case_style(name)));
    // A single word fits both camelCase and snake_case, so it does not vote between them.
    auto telling = styles;
    std::erase(telling, "word");
    return {.style = detail::dominant(telling.empty() ? styles : telling),
            .suffix = detail::common_suffix(names)};
}

std::vector<std::string> drift(const Convention& convention, std::string_view name) {
    std::vector<std::string> reasons;
    if (convention.style && *convention.style != "other") {
        const auto style = style_name(detail::case_style(name));
        if (!fits(style, *convention.style))
            reasons.push_back("naming style " + std::string{style} + " ≠ sibling " +
                              *convention.style);
    }
    if (convention.suffix && !name.ends_with(*convention.suffix))
        reasons.push_back("missing common suffix \"" + *convention.suffix + "\"");
    return reasons;
}

SupplyResult<GateResult> run(const DiffInput& input) {
    GateResult result{.gate = GateResult::Gate::ConventionDrift,
                      .pass = true,
                      .anchors = {},
                      .suggestion = std::nullopt};
    std::vector<const FunctionNode*> siblings;
    if (input.siblings)
        for (const auto& sibling : *input.siblings)
            if (sibling.id) siblings.push_back(&sibling);
    if (siblings.empty() || changed_anchors(input).empty()) return result;

    const auto convention = convention_of(siblings);
    std::vector<AnchorId> anchors;
    std::vector<std::string> lines;
    for (const auto& function : input.changed) {
        if (!function.id || mandated(function)) continue;
        const auto reasons = drift(convention, function.name);
        if (reasons.empty()) continue;
        anchors.push_back(*function.id);
        lines.push_back("  - " + function.name + ": " + detail::join(reasons, "; "));
    }
    if (anchors.empty()) return result;
    result.pass = false;
    result.anchors = detail::unique_anchors(std::move(anchors));
    result.suggestion =
        "Naming/idiom diverges from siblings:\n" + detail::sorted_lines(std::move(lines));
    return result;
}
} // namespace

detail::CaseStyle detail::case_style(std::string_view name) {
    if (!name.empty() && name.find_first_not_of(kAlnum) == std::string_view::npos) {
        if (lower(name.front()))
            return std::ranges::any_of(name, upper) ? CaseStyle::Camel : CaseStyle::Word;
        if (upper(name.front())) return CaseStyle::Pascal;
    }
    return snake_case(name) ? CaseStyle::Snake : CaseStyle::Other;
}

std::optional<std::string> detail::dominant(std::span<const std::string> values) {
    lapilli::OrderedMap<std::string, std::size_t> counts;
    for (const auto& value : values) counts.set(value, counts.get_copy(value).value_or(0) + 1);
    const auto best = std::ranges::max_element(counts, [](const auto& left, const auto& right) {
        if (left.second != right.second) return left.second < right.second;
        return lapilli::text::js_compare(left.first, right.first) > 0;
    });
    if (best == counts.end()) return std::nullopt;
    return best->first;
}

std::optional<std::string> detail::common_suffix(std::span<const std::string> names) {
    if (names.size() < 2) return std::nullopt;
    const auto first = trailing_word(names.front());
    if (first.empty()) return std::nullopt;
    if (std::ranges::any_of(names, [&](const auto& name) { return trailing_word(name) != first; }))
        return std::nullopt;
    return std::string{first};
}

bool detail::is_jsx_component(std::string_view name, std::optional<std::string_view> file_path) {
    if (!file_path || !(file_path->ends_with(".tsx") || file_path->ends_with(".jsx"))) return false;
    return case_style(name) == CaseStyle::Pascal;
}

Gate convention_drift_gate() {
    return {.name = GateResult::Gate::ConventionDrift, .severity = RuleSeverity::Warn, .run = run};
}
} // namespace anatomia::supply
