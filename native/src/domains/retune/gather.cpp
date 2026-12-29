#include "domains/retune/gather.hpp"

#include "domains/retune/artifacts.hpp"

#include <lapilli/text.hpp>

#include <exception>

namespace anatomia::domains::retune {
namespace {

// Each optional document fails independently, including a directory named *.md.
std::optional<std::string> document(std::string_view repo, std::string_view dir,
                                    std::string_view name) {
    try {
        return detail::read(detail::child(detail::directory(repo, dir), name));
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

// Keep the first four matching lines, including an empty title after JS whitespace.
void headings(std::vector<std::string>& out, const std::string& name, std::string_view text) {
    std::size_t count = 0;
    while (!text.empty() && count < 4) {
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        text = end == text.npos ? std::string_view{} : text.substr(end + 1);
        if (end != line.npos && line.ends_with('\r')) line.remove_suffix(1);
        const auto depth = line.find_first_not_of('#');
        if (depth == 0 || depth > 3) continue;
        line.remove_prefix(depth);
        const auto title = lapilli::text::js_trim_start(line);
        if (title.size() == line.size()) continue;
        out.push_back((count == 0 ? name + ": " : "  · ") + lapilli::text::js_trim_end(title));
        ++count;
    }
}
} // namespace

std::string gather_purpose(std::string_view repo_path) {
    std::vector<std::string> docs;
    for (const std::string name : {"README.md", "DESIGN.md"}) {
        if (const auto text = document(repo_path, "", name))
            docs.push_back("# " + name + "\n" + *text);
    }
    return lapilli::text::js_join(docs, "\n\n");
}

std::vector<std::string> gather_spec_headings(std::string_view repo_path) {
    std::vector<std::string> result;
    try {
        constexpr std::string_view kDir = "spec/feature";
        for (const auto& name : detail::entries(detail::directory(repo_path, kDir))) {
            if (!name.ends_with(".md")) continue;
            const auto text = document(repo_path, kDir, name);
            if (text) headings(result, name, *text);
        }
    } catch (const std::exception&) {
        return {};
    }
    return result;
}

} // namespace anatomia::domains::retune
