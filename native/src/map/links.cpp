#include "map/links.hpp"

#include "map/detail.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <optional>

namespace anatomia::map {
namespace {
constexpr std::size_t kMaxLinks = 6;
constexpr std::size_t kMinNameLength = 3;
constexpr std::size_t kMinCodeLength = 2;

bool ascii(std::string_view text) {
    return std::ranges::all_of(text, [](char c) { return static_cast<unsigned char>(c) < 0x80; });
}
bool word(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}
std::string escape(std::string_view value) {
    constexpr std::string_view kSpecial = R"(.*+?^${}()|[]\)";
    std::string out;
    for (const char c : value) {
        if (kSpecial.find(c) != kSpecial.npos) out += '\\';
        out += c;
    }
    return out;
}

// One document in the two spellings that name lookups need.
struct Document {
    std::string_view text;
    std::string lower;

    // A case-insensitive match. JavaScript never folds a non-ASCII letter to an ASCII one, so an
    // ASCII name needs no regular expression.
    [[nodiscard]] bool names(std::string_view name) const {
        if (ascii(name)) return lower.contains(lapilli::text::ascii_lower(name));
        auto pattern = detail::regex(escape(name), "i");
        return detail::exec(pattern, text).has_value();
    }
    // A short code must stand alone. "Ip" inside "Script" is not a mention.
    [[nodiscard]] bool isolates(std::string_view code) const {
        for (auto at = text.find(code); at != text.npos; at = text.find(code, at + 1)) {
            const auto end = at + code.size();
            if ((at == 0 || !word(text[at - 1])) && (end == text.size() || !word(text[end])))
                return true;
        }
        return false;
    }
};

std::optional<std::string> mention_of(const Document& document, const ProjectCode& project) {
    if (lapilli::text::js_length(project.name) >= kMinNameLength && document.names(project.name))
        return project.name;
    if (lapilli::text::js_length(project.code) >= kMinCodeLength && document.isolates(project.code))
        return project.code;
    return std::nullopt;
}

void collect(std::string_view text, std::string_view pattern, std::string_view flags,
             const std::function<void(std::string)>& add) {
    auto expression = detail::regex(pattern, flags);
    while (const auto match = detail::exec(expression, text))
        add(lapilli::text::to_utf8(match->captures.at(0).value_or(u"")));
}

std::vector<std::string> surfaces(std::string_view text) {
    lapilli::OrderedSet<TextKey> out;
    if (lapilli::text::ascii_lower(text).contains("loopback"))
        collect(text, R"(\bloopback[\s:]+(\d{2,5})\b)", "gi",
                [&](const std::string& port) { out.add({"loopback " + port}); });
    if (text.contains("/api/"))
        collect(text, R"((?:^|[\s(`"'])(\/api\/[A-Za-z0-9_:\-/.]*))", "g", [&](std::string route) {
            while (route.ends_with('.')) route.pop_back();
            out.add({std::move(route)});
        });
    std::vector<std::string> routes;
    for (const auto& route : out) routes.push_back(route.text);
    return routes;
}

std::vector<DomainMapLink> links(std::string_view text, std::span<const ProjectCode> roster,
                                 std::string_view self_project) {
    if (text.empty()) return {};
    const Document document{text, lapilli::text::ascii_lower(text)};
    lapilli::OrderedMap<TextKey, DomainMapLink> found;
    for (const auto& project : roster) {
        if (project.id == self_project) continue;
        if (auto via = mention_of(document, project))
            found.set({"p:" + project.id},
                      {project.id, DomainMapLinkKind::Project, project.name, std::move(*via)});
    }
    for (const auto& route : surfaces(text))
        found.set({"s:" + route},
                  {std::string{self_project}, DomainMapLinkKind::Service, route, route});
    std::vector<DomainMapLink> out;
    for (const auto& entry : found) {
        if (out.size() == kMaxLinks) break;
        out.push_back(entry.second);
    }
    return out;
}
} // namespace

MapResult<std::vector<DomainMapLink>> extract_links(std::string_view text,
                                                    std::span<const ProjectCode> roster,
                                                    std::string_view self_project) noexcept {
    return detail::checked(links, text, roster, self_project);
}
MapResult<std::vector<std::string>> http_surfaces(std::string_view text) noexcept {
    return detail::checked(surfaces, text);
}
} // namespace anatomia::map
