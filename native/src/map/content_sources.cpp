#include "map/content_sources.hpp"

#include "common/js/regex.hpp"
#include "map/detail.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <system_error>

namespace anatomia::map {
namespace {
namespace fs = std::filesystem;
constexpr std::size_t kMaxRules = 64;
constexpr std::size_t kMaxGlob = 1024;
constexpr unsigned kMaxDepth = 8;
struct Rule {
    js::Regex pattern;
    bool directory;
    bool manifest;
};

bool safe(std::string glob) {
    if (glob.empty() || lapilli::text::js_length(glob) > kMaxGlob) return false;
    std::ranges::replace(glob, '\\', '/');
    constexpr std::string_view kLetters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    if (glob.front() == '/' ||
        (glob.size() >= 3 && kLetters.find(glob[0]) != kLetters.npos && glob.substr(1, 2) == ":/"))
        return false;
    for (const auto& part : lapilli::text::js_split(glob, "/"))
        if (part == "..") return false;
    return true;
}

js::Regex glob_pattern(std::string_view glob) {
    while (glob.ends_with('/')) glob.remove_suffix(1);
    std::string pattern = "^";
    constexpr std::string_view kSpecial = R"(.+?^${}()|[]\)";
    while (!glob.empty()) {
        if (glob.starts_with("**")) {
            pattern += ".*";
            glob.remove_prefix(2);
            if (glob.starts_with('/')) glob.remove_prefix(1);
            continue;
        }
        if (glob.front() == '*')
            pattern += "[^/]*";
        else {
            if (kSpecial.find(glob.front()) != kSpecial.npos) pattern += '\\';
            pattern += glob.front();
        }
        glob.remove_prefix(1);
    }
    auto result = js::Regex::compile(pattern + "$");
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(result).value();
}

std::optional<Rule> read_rule(const lapilli::Json& item) {
    if (!item.contains("glob") || !item.at("glob").is_string() || !item.contains("nameFrom"))
        return {};
    const auto glob = item.at("glob").get<std::string>();
    const auto& name = item.at("nameFrom");
    const bool manifest = name == "manifest.json:title";
    if (!safe(glob) ||
        (!manifest && name != "h1" && name != "frontmatter:title" && name != "dirname"))
        return {};
    return Rule{glob_pattern(glob), glob.ends_with('/') || manifest, manifest};
}
std::vector<Rule> load_rules(const fs::path& root) {
    const auto input = lapilli::fs::read_file(root / lapilli::fs::from_utf8(kContentSourcesRel),
                                              lapilli::json::JsonLimits{}.max_bytes);
    if (input.status == lapilli::fs::ReadStatus::too_large)
        throw std::length_error("content-sources.json");
    if (input.status != lapilli::fs::ReadStatus::ok) return {};
    const auto parsed = lapilli::json::try_parse(input.bytes);
    if (!parsed) return {};
    const auto& list = parsed->contains("sources") ? parsed->at("sources") : *parsed;
    if (!list.is_array() || list.size() > kMaxRules) return {};
    std::vector<Rule> out;
    for (const auto& item : list) {
        auto rule = read_rule(item);
        if (!rule) return {};
        out.push_back(std::move(*rule));
    }
    return out;
}

using Paths = std::set<std::string, lapilli::text::JsLess>;
void match_rules(std::vector<Rule>& rules, Paths& files, const std::string& rel, bool directory) {
    for (auto& rule : rules) {
        if (directory != rule.directory) continue;
        const auto match = rule.pattern.test(rel);
        if (!match) throw std::runtime_error(match.error().message);
        if (*match) files.insert(rule.manifest ? rel + "/manifest.json" : rel);
    }
}
void visit(const fs::path& root, const fs::path& dir, unsigned depth, std::vector<Rule>& rules,
           Paths& files) {
    if (depth > kMaxDepth) return;
    std::error_code error;
    for (fs::directory_iterator it(dir, error); !error && it != fs::directory_iterator{};
         it.increment(error)) {
        const auto& path = it->path();
        const auto name = lapilli::fs::to_utf8(path.filename());
        if (name.starts_with('.')) continue;
        const bool directory = fs::is_directory(it->symlink_status(error));
        if (error) continue;
        auto rel = lapilli::fs::to_posix(path.lexically_relative(root));
        std::ranges::replace(rel, '\\', '/');
        match_rules(rules, files, rel, directory);
        if (directory && name != "node_modules" && name != "dist")
            visit(root, path, depth + 1, rules, files);
    }
}
} // namespace
MapResult<std::vector<std::string>> collect_content_source_files(
    std::string_view repo_path) noexcept {
    return detail::checked([&] {
        const auto root = lapilli::fs::from_utf8(repo_path);
        auto rules = load_rules(root);
        Paths files;
        if (!rules.empty()) visit(root, root, 0, rules, files);
        return std::vector<std::string>(files.begin(), files.end());
    });
}
} // namespace anatomia::map
