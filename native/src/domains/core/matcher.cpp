// @spec オントロジー（プラグイン式）
#include "domains/core/matcher.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
namespace anatomia::domains {
using lapilli::text::js_trim;
std::optional<std::string> decode_metavar(std::string_view text) {
    constexpr std::string_view kPrefix = "ANATOMIA_META_";
    const auto value = js_trim(text);
    if (!value.starts_with(kPrefix) || value.size() == kPrefix.size() ||
        value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", kPrefix.size()) !=
            std::string::npos)
        return {};
    return "$" + value.substr(kPrefix.size());
}
bool is_metavar(std::string_view text) { return decode_metavar(text).has_value(); }
namespace {
// Ignore comments and delimiters but keep anonymous operators for structural comparison.
AstNode::Children meaningful_children(const AstNode& parent) {
    AstNode::Children result;
    for (const auto* child : parent.children) {
        if (!child || child->is_extra || child->type == "comment") continue;
        if (!child->is_named) {
            constexpr std::string_view kPunctuation = "(){}[],;:";
            const auto trimmed = js_trim(child->text);
            if (trimmed.empty() || (trimmed.size() == 1 && kPunctuation.contains(trimmed)))
                continue;
        }
        result.push_back(child);
    }
    return result;
}
using Pair = std::pair<const AstNode*, const AstNode*>;
bool align_children(const AstNode::Children& pattern, const AstNode::Children& code,
                    std::vector<Pair>& work) {
    const auto star = std::ranges::find_if(
        pattern, [](const auto* node) { return js_trim(node->text) == "ANATOMIA_DOTS"; });
    const bool wildcard = star != pattern.end();
    if (wildcard ? code.size() < pattern.size() - 1 : code.size() != pattern.size()) return false;
    const auto prefix = static_cast<std::size_t>(star - pattern.begin());
    for (auto i = pattern.size(); i > 0; --i) {
        const auto index = i - 1;
        if (index == prefix) continue;
        const auto other = index < prefix ? index : code.size() - (pattern.size() - index);
        work.emplace_back(pattern[index], code[other]);
    }
    return true;
}
// Bind metavariables on first use and require the same trimmed text on later occurrences.
std::optional<MatchResult> match_subtree(const AstNode& root, const AstNode& candidate) {
    std::vector<Pair> work{{&root, &candidate}};
    MatchResult result;
    while (!work.empty()) {
        const auto [pattern, code] = work.back();
        work.pop_back();
        if (const auto meta = decode_metavar(pattern->text)) {
            const auto value = js_trim(code->text);
            if (const auto* existing = result.bindings.get(*meta); existing && *existing != value)
                return {};
            result.bindings.set(*meta, value);
            continue;
        }
        if (pattern->type != code->type) return {};
        const auto lhs = meaningful_children(*pattern);
        const auto rhs = meaningful_children(*code);
        if (lhs.empty() && rhs.empty() && js_trim(pattern->text) != js_trim(code->text)) return {};
        if (!align_children(lhs, rhs, work)) return {};
    }
    return result;
}
} // namespace
std::optional<MatchResult> match_template_ast(const AstNode& pattern_root,
                                              const AstNode& code_root) {
    AstNode::Children work{&code_root};
    while (!work.empty()) {
        const auto* candidate = work.back();
        work.pop_back();
        if (!candidate) continue;
        const auto result = match_subtree(pattern_root, *candidate);
        if (result) return result;
        work.insert(work.end(), candidate->children.rbegin(), candidate->children.rend());
    }
    return {};
}
} // namespace anatomia::domains
