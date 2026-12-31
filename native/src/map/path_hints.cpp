#include "map/path_hints.hpp"

#include "map/detail.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>

namespace anatomia::map {
namespace {
using Strings = std::vector<std::string>;
constexpr std::size_t kMaxLiteralPaths = 32;

bool letter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool alnum(char c) { return letter(c) || (c >= '0' && c <= '9'); }
bool any_of(char c, std::string_view set) { return set.find(c) != set.npos; }

// The literal after the backslash at `at`, or nothing for a class or a dangling backslash.
std::optional<char> escaped(std::string_view text, std::size_t at) {
    if (at + 1 >= text.size() || alnum(text[at + 1])) return std::nullopt;
    return text[at + 1];
}

// Split a group at its unescaped "|" delimiters.
std::optional<Strings> literal_alternatives(std::string_view inner) {
    Strings out{""};
    for (std::size_t at = 0; at < inner.size(); ++at) {
        if (inner[at] == '\\') {
            const auto next = escaped(inner, at);
            if (!next) return std::nullopt;
            out.back() += *next;
            ++at;
        } else if (inner[at] == '|') {
            out.emplace_back();
        } else if (any_of(inner[at], ".*+?[]{}()^$")) {
            return std::nullopt;
        } else {
            out.back() += inner[at];
        }
    }
    return out;
}

struct Group {
    Strings alternatives;
    std::size_t end;
};
// A "(a|b)" or "(?:a|b)" group. A trailing "?" makes one of the alternatives empty.
std::optional<Group> read_group(std::string_view body, std::size_t start) {
    const auto open = start + (body.substr(start).starts_with("(?:") ? 3U : 1U);
    const auto close = body.find(')', open);
    if (close == body.npos) return std::nullopt;
    auto alternatives = literal_alternatives(body.substr(open, close - open));
    if (!alternatives) return std::nullopt;
    const auto next = close + 1 < body.size() ? body[close + 1] : '\0';
    if (any_of(next, "*+{")) return std::nullopt;
    if (next == '?') alternatives->emplace_back();
    return Group{std::move(*alternatives), close + (next == '?' ? 2U : 1U)};
}

// Nothing as soon as the pattern needs more than literals and simple alternations.
std::optional<Strings> expand_literal_paths(std::string_view body) {
    Strings out{""};
    for (std::size_t at = 0; at < body.size();) {
        if (body[at] == '(') {
            const auto group = read_group(body, at);
            if (!group || out.size() * group->alternatives.size() > kMaxLiteralPaths)
                return std::nullopt;
            Strings next;
            for (const auto& path : out)
                for (const auto& alternative : group->alternatives)
                    next.push_back(path + alternative);
            out = std::move(next);
            at = group->end;
            continue;
        }
        auto literal = body[at];
        if (literal == '\\') {
            const auto next = escaped(body, at);
            if (!next) return std::nullopt;
            literal = *next;
            ++at;
        } else if (any_of(literal, ".*+?[]{}|^$")) {
            return std::nullopt;
        }
        for (auto& path : out) path += literal;
        ++at;
    }
    return out;
}

// Tails that match any name at or below the prefix. One that constrains the name does not
// claim the directory.
bool subtree_tail(std::string_view rest) {
    for (const std::string_view deep : {"(?:.*/)?", ".*/"}) {
        if (!rest.starts_with(deep)) continue;
        rest.remove_prefix(deep.size());
        break;
    }
    constexpr std::array<std::string_view, 5> kTails{"", "[^/]*", "[^/]+", ".*", ".+"};
    return std::ranges::contains(kTails, rest);
}

Strings subtree_prefix(std::string_view body) {
    std::string unescaped;
    for (std::size_t at = 0; at < body.size(); ++at) {
        if (body[at] == '\\' && at + 1 < body.size() && any_of(body[at + 1], ".-/")) ++at;
        unescaped += body[at];
    }
    std::string prefix;
    std::string_view rest = unescaped;
    while (!rest.empty()) {
        const auto slash = rest.find('/');
        const auto segment = rest.substr(0, slash);
        if (segment.find_first_of(R"(\^$*+?()[]{}|)") != segment.npos) break;
        if (!segment.empty()) prefix.append(prefix.empty() ? "" : "/").append(segment);
        rest = slash == rest.npos ? std::string_view{} : rest.substr(slash + 1);
    }
    if (!subtree_tail(rest) || !is_safe_path_hint(prefix)) return {};
    return {prefix};
}

Strings hints(std::string_view pattern) {
    for (const std::string_view anchor : {"(^|/)", "^"})
        if (pattern.starts_with(anchor)) pattern.remove_prefix(anchor.size());
    if (pattern.ends_with('$')) pattern.remove_suffix(1);
    auto literal = expand_literal_paths(pattern);
    if (!literal) return subtree_prefix(pattern);
    Strings out;
    for (auto& path : *literal) {
        while (path.ends_with('/')) path.pop_back();
        if (is_safe_path_hint(path) && !std::ranges::contains(out, path))
            out.push_back(std::move(path));
    }
    return out;
}
} // namespace

bool is_safe_path_hint(std::string_view path) {
    if (path.empty() || path.starts_with('/') || path.contains('\\') || path.contains('\0'))
        return false;
    if (path.size() >= 2 && letter(path[0]) && path[1] == ':') return false;
    return std::ranges::none_of(lapilli::text::js_split(path, "/"), [](const auto& segment) {
        return segment.empty() || segment == "." || segment == "..";
    });
}
MapResult<Strings> path_hints_from_pattern(std::string_view pattern) noexcept {
    return detail::checked(hints, pattern);
}
MapResult<std::optional<std::string>> path_hint_from_pattern(std::string_view pattern) noexcept {
    return detail::checked([&]() -> std::optional<std::string> {
        const auto found = hints(pattern);
        return found.empty() ? std::nullopt : std::optional{found.front()};
    });
}
} // namespace anatomia::map
