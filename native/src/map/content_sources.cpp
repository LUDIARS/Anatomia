#include "map/content_sources.hpp"

#include "fs/walk.hpp"
#include "map/detail.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <stdexcept>
#include <system_error>

namespace anatomia::map {
namespace {
namespace fs = std::filesystem;
using lapilli::Json;
constexpr std::size_t kMaxRules = 64;
constexpr std::size_t kMaxGlob = 1024;
constexpr unsigned kMaxDepth = 8;
constexpr std::string_view kLetters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr std::string_view kAlnum =
    "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";

struct WalkEntry {
    std::string path;
    bool directory;
};
struct Match {
    std::string path;
    bool directory;
    ContentNameSource name_from;
};
struct Matches {
    std::vector<Match> matches;
    std::vector<WalkEntry> entries;
};
// A spec/feature document, keyed by the slug of its file stem.
struct SpecDoc {
    std::string slug;
    std::string path;
};

bool safe(std::string glob) {
    if (glob.empty() || lapilli::text::js_length(glob) > kMaxGlob) return false;
    std::ranges::replace(glob, '\\', '/');
    if (glob.front() == '/' ||
        (glob.size() >= 3 && kLetters.find(glob[0]) != kLetters.npos && glob.substr(1, 2) == ":/"))
        return false;
    return !std::ranges::contains(lapilli::text::js_split(glob, "/"), "..");
}

std::optional<ContentNameSource> name_source(const Json& value) {
    if (value == "manifest.json:title") return ContentNameSource::ManifestTitle;
    if (value == "h1") return ContentNameSource::Heading;
    if (value == "frontmatter:title") return ContentNameSource::FrontmatterTitle;
    if (value == "dirname") return ContentNameSource::Dirname;
    return std::nullopt;
}

// These diagnostics follow the declaration's path into the map's notes.
std::vector<ContentSourceRule> read_rules(const Json& parsed) {
    if (parsed.is_null())
        throw std::invalid_argument("Cannot read properties of null (reading 'sources')");
    const auto* list = &parsed;
    if (!parsed.is_array()) {
        const auto found = parsed.is_object() ? parsed.find("sources") : parsed.end();
        if (!parsed.is_object() || found == parsed.end() || !found->is_array())
            throw std::invalid_argument("配列 (または { sources: [...] }) ではありません");
        list = &*found;
    }
    if (list->size() > kMaxRules)
        throw std::invalid_argument("要素数は " + std::to_string(kMaxRules) +
                                    " 以下にしてください");
    std::vector<ContentSourceRule> rules;
    for (const auto& item : *list) {
        if (item.is_null())
            throw std::invalid_argument("Cannot read properties of null (reading 'glob')");
        const auto field = [&](const char* key) {
            return item.is_object() && item.contains(key) ? item.at(key) : Json(nullptr);
        };
        const auto glob = field("glob");
        const auto source = name_source(field("nameFrom"));
        if (!glob.is_string() || !safe(glob.get<std::string>()) || !source)
            throw std::invalid_argument("不正な要素 (" + std::to_string(rules.size() + 1) +
                                        " 件目)");
        rules.push_back({glob.get<std::string>(), *source});
    }
    return rules;
}

// Error.message of a failed readFile, or nothing when the file does not exist.
std::optional<std::string> read_failure(const fs::path& path) {
    std::error_code error;
    const auto status = fs::status(path, error);
    if (error == std::errc::not_a_directory)
        return "ENOTDIR: not a directory, open '" + lapilli::fs::to_utf8(path) + "'";
    if (status.type() == fs::file_type::not_found) return std::nullopt;
    if (fs::is_directory(status)) return "EISDIR: illegal operation on a directory, read";
    return "EACCES: permission denied, open '" + lapilli::fs::to_utf8(path) + "'";
}

ContentSources load(std::string_view repo_path) {
    const auto path =
        lapilli::fs::from_utf8(repo_path) / lapilli::fs::from_utf8(kContentSourcesRel);
    const std::string label{kContentSourcesRel};
    const auto input = lapilli::fs::read_file(path, lapilli::json::JsonLimits{}.max_bytes);
    if (input.status != lapilli::fs::ReadStatus::ok) {
        const auto reason = input.status == lapilli::fs::ReadStatus::too_large
                                ? std::optional<std::string>{"too large"}
                                : read_failure(path);
        if (!reason) return {};
        return {std::nullopt, label + " を読めません: " + *reason};
    }
    const auto parsed = detail::parse_json(input.bytes);
    if (!parsed) return {std::nullopt, label + " が不正です: JSON を解析できません"};
    try {
        return {read_rules(*parsed), std::nullopt};
    } catch (const std::invalid_argument& error) {
        return {std::nullopt, label + " が不正です: " + error.what()};
    }
}

js::Regex glob_pattern(std::string_view glob) {
    std::string pattern = "^";
    constexpr std::string_view kSpecial = R"(.+?^${}()|[]\)";
    while (!glob.empty()) {
        if (glob.starts_with("**")) {
            pattern += ".*";
            glob.remove_prefix(2);
            if (glob.starts_with('/')) glob.remove_prefix(1);
            continue;
        }
        if (glob.front() == '*') {
            pattern += "[^/]*";
        } else {
            if (kSpecial.find(glob.front()) != kSpecial.npos) pattern += '\\';
            pattern += glob.front();
        }
        glob.remove_prefix(1);
    }
    return detail::regex(pattern + "$");
}

void visit(const fs::path& dir, const std::string& prefix, unsigned depth,
           std::vector<WalkEntry>& out) {
    if (depth > kMaxDepth) return;
    std::error_code error;
    std::vector<fs::directory_entry> children;
    for (fs::directory_iterator it(dir, error); !error && it != fs::directory_iterator{};
         it.increment(error))
        children.push_back(*it);
    // Node lists names in byte order. It matters only for names that compare equal below.
    std::ranges::sort(children, {}, [](const auto& entry) { return entry.path().native(); });
    for (const auto& child : children) {
        const auto name = lapilli::fs::to_utf8(child.path().filename());
        if (name.starts_with('.')) continue;
        std::error_code failed;
        const bool directory = fs::is_directory(child.symlink_status(failed));
        auto rel = prefix + name;
        std::ranges::replace(rel, '\\', '/');
        out.push_back({rel, directory});
        if (directory && !anatomia::fs::exclude_dirs().has(name))
            visit(child.path(), rel + "/", depth + 1, out);
    }
}

std::vector<WalkEntry> walk_entries(std::string_view repo_path) {
    std::vector<WalkEntry> out;
    const auto root = lapilli::fs::from_utf8(repo_path);
    std::error_code error;
    if (!fs::is_directory(root, error)) return out;
    visit(root, "", 0, out);
    std::ranges::stable_sort(out, [](const WalkEntry& a, const WalkEntry& b) {
        return detail::compare(a.path, b.path) < 0;
    });
    return out;
}

// Enumerate the repository once and apply every rule to the same listing.
Matches resolve_matches(std::string_view repo_path, std::span<const ContentSourceRule> rules) {
    Matches out{{}, walk_entries(repo_path)};
    for (const auto& rule : rules) {
        const bool directory =
            rule.glob.ends_with('/') || rule.name_from == ContentNameSource::ManifestTitle;
        std::string_view glob = rule.glob;
        while (glob.ends_with('/')) glob.remove_suffix(1);
        auto pattern = glob_pattern(glob);
        for (const auto& entry : out.entries) {
            if (entry.directory != directory) continue;
            if (detail::exec(pattern, entry.path))
                out.matches.push_back({entry.path, directory, rule.name_from});
        }
    }
    return out;
}

// "shadow_play" and "Shadow Play" both key on "shadow-play".
std::string slug_of(std::string_view value) {
    const auto units = lapilli::text::to_utf16(detail::text_value(js::to_lower(value)));
    std::u16string out;
    for (const auto unit : units) {
        if (unit != u'.' && unit != u'_' && unit != u'-' && !detail::is_space(unit))
            out += unit;
        else if (!out.ends_with(u'-'))
            out += u'-';
    }
    std::u16string_view slug = out;
    if (slug.starts_with(u'-')) slug.remove_prefix(1);
    if (slug.ends_with(u'-')) slug.remove_suffix(1);
    return lapilli::text::to_utf8(slug);
}

std::vector<SpecDoc> spec_doc_index(const std::vector<WalkEntry>& entries) {
    std::vector<SpecDoc> docs;
    for (const auto& entry : entries) {
        const auto name = detail::last_segment(entry.path);
        const auto stem = detail::without_md(name);
        const auto dir = std::string_view{entry.path}.substr(0, entry.path.size() - name.size());
        if (entry.directory || stem.empty() || stem.size() == name.size() || !dir.ends_with('/') ||
            !lapilli::text::ascii_iequals(dir.substr(0, dir.size() - 1), kSpecFeatureRel))
            continue;
        docs.push_back({slug_of(stem), entry.path});
    }
    std::ranges::stable_sort(docs, [](const SpecDoc& a, const SpecDoc& b) {
        const auto order = detail::compare(a.slug, b.slug);
        return order != 0 ? order < 0 : detail::compare(a.path, b.path) < 0;
    });
    return docs;
}

// Exact stem first, then the only "<slug>-..." document. Never a looser match, which would bind
// unrelated documents to a short directory name.
std::optional<std::string> spec_doc_for(const std::vector<SpecDoc>& docs, const std::string& slug) {
    if (slug.empty()) return std::nullopt;
    std::vector<const SpecDoc*> exact, prefixed;
    for (const auto& doc : docs) {
        if (doc.slug == slug) exact.push_back(&doc);
        if (doc.slug.starts_with(slug + "-")) prefixed.push_back(&doc);
    }
    const auto& found = exact.empty() ? prefixed : exact;
    return found.size() == 1 ? std::optional{found.front()->path} : std::nullopt;
}

// `#\s+(.+?)\s*$` on one line, trimmed. An empty text is a match without a usable name.
std::optional<std::string> heading_text(std::string_view line) {
    if (!line.starts_with('#')) return std::nullopt;
    const auto rest = lapilli::text::to_utf16(line.substr(1));
    if (rest.empty() || !detail::is_space(rest.front())) return std::nullopt;
    constexpr std::u16string_view kBreaks = u"\n\r\u2028\u2029";
    auto text = lapilli::text::js_trim(line.substr(1));
    if (text.empty())
        return rest.find_first_not_of(kBreaks, 1) == rest.npos ? std::nullopt
                                                               : std::optional<std::string>{""};
    if (lapilli::text::to_utf16(text).find_first_of(kBreaks) != rest.npos) return std::nullopt;
    return text;
}

std::optional<std::string> heading(std::string_view markdown) {
    std::optional<std::string> found;
    detail::each_line(markdown, [&](std::string_view line) {
        found = heading_text(line);
        return found.has_value();
    });
    if (!found) return found;
    std::erase_if(*found, [](char c) { return c == '#' || c == '*' || c == '`'; });
    *found = lapilli::text::js_trim(*found);
    return found->empty() ? std::nullopt : found;
}

std::optional<std::string> frontmatter_title(std::string_view markdown) {
    auto block = detail::regex(R"(^---\r?\n([\s\S]*?)\r?\n---)");
    const auto body = detail::exec(block, markdown);
    if (!body || !body->captures.at(0)) return std::nullopt;
    auto line = detail::regex(R"(^title:\s*(.+?)\s*$)", "m");
    const auto title = detail::exec(line, lapilli::text::to_utf8(*body->captures.at(0)));
    if (!title || !title->captures.at(0)) return std::nullopt;
    auto text = lapilli::text::to_utf8(*title->captures.at(0));
    if (text.starts_with('"') || text.starts_with('\'')) text.erase(0, 1);
    if (text.ends_with('"') || text.ends_with('\'')) text.pop_back();
    text = lapilli::text::js_trim(text);
    return text.empty() ? std::nullopt : std::optional{std::move(text)};
}

std::optional<ContentEntry> manifest_entry(const fs::path& root, const Match& match) {
    const auto text =
        detail::read_text(root / lapilli::fs::from_utf8(match.path) / "manifest.json");
    const auto parsed = text ? detail::parse_json(*text) : std::nullopt;
    if (!parsed || !parsed->is_object()) return std::nullopt;
    const auto present = [&](const char* key) {
        return parsed->contains(key) && !parsed->at(key).is_null();
    };
    const auto* key = present("title") ? "title" : "name";
    if (!present(key) || !parsed->at(key).is_string()) return std::nullopt;
    auto name = lapilli::text::js_trim(parsed->at(key).get<std::string>());
    if (name.empty()) return std::nullopt;
    return ContentEntry{std::move(name), match.path, std::nullopt};
}

// Bind a directory to the spec document about the same thing, so one entry carries both the code
// location and the name that a person wrote.
std::optional<ContentEntry> dirname_entry(const fs::path& root, const Match& match,
                                          const std::vector<SpecDoc>& docs) {
    auto stem = detail::last_segment(match.path);
    const auto extension = detail::end_of_last(stem, '.');
    if (!match.directory && extension > 0 && extension < stem.size() &&
        stem.find_first_not_of(kAlnum, extension) == stem.npos)
        stem = stem.substr(0, extension - 1);
    if (const auto spec = spec_doc_for(docs, slug_of(stem))) {
        const auto text = detail::read_text(root / lapilli::fs::from_utf8(*spec));
        if (auto name = heading(text.value_or("")))
            return ContentEntry{std::move(*name), match.path, spec};
    }
    std::u16string name;
    for (const auto unit : lapilli::text::to_utf16(stem)) {
        if (unit != u'.' && unit != u'_' && unit != u'-' && !detail::is_space(unit))
            name += unit;
        else if (!name.ends_with(u' '))
            name += u' ';
    }
    auto text = lapilli::text::js_trim(lapilli::text::to_utf8(name));
    if (text.empty()) return std::nullopt;
    return ContentEntry{std::move(text), match.path, std::nullopt};
}

std::optional<ContentEntry> read_entry(const fs::path& root, const Match& match,
                                       const std::vector<SpecDoc>& docs) {
    if (match.name_from == ContentNameSource::ManifestTitle) return manifest_entry(root, match);
    if (match.name_from == ContentNameSource::Dirname) return dirname_entry(root, match, docs);
    const auto text = detail::read_text(root / lapilli::fs::from_utf8(match.path));
    if (!text) return std::nullopt;
    auto name =
        match.name_from == ContentNameSource::Heading ? heading(*text) : frontmatter_title(*text);
    if (!name) return std::nullopt;
    return ContentEntry{std::move(*name), match.path, match.path};
}

bool has_content_path(const ContentEntry& entry) { return entry.spec && entry.path != *entry.spec; }

std::vector<ContentEntry> collect_entries(std::string_view repo_path,
                                          std::span<const ContentSourceRule> rules) {
    const auto resolved = resolve_matches(repo_path, rules);
    const auto docs = spec_doc_index(resolved.entries);
    const auto root = lapilli::fs::from_utf8(repo_path);
    std::vector<ContentEntry> out;
    lapilli::OrderedMap<TextKey, std::size_t> seen;
    for (const auto& match : resolved.matches) {
        auto entry = read_entry(root, match, docs);
        if (!entry) continue;
        // One spec document describes one thing, however many rules select it.
        const TextKey key{entry->spec ? *entry->spec : entry->name + '\0' + entry->path};
        const auto* existing = seen.get(key);
        if (!existing) {
            seen.set(key, out.size());
            out.push_back(std::move(*entry));
        } else if (has_content_path(*entry) && !has_content_path(out.at(*existing))) {
            out.at(*existing) = std::move(*entry);
        }
    }
    return out;
}
} // namespace

MapResult<ContentSources> load_content_sources(std::string_view repo_path) noexcept {
    return detail::checked(load, repo_path);
}
MapResult<std::vector<ContentEntry>> collect_content_entries(
    std::string_view repo_path, std::span<const ContentSourceRule> rules) noexcept {
    return detail::checked(collect_entries, repo_path, rules);
}
MapResult<std::vector<std::string>> collect_content_source_files(
    std::string_view repo_path, std::span<const ContentSourceRule> rules) noexcept {
    return detail::checked([&] {
        std::vector<std::string> files;
        for (const auto& match : resolve_matches(repo_path, rules).matches)
            files.push_back(match.name_from == ContentNameSource::ManifestTitle
                                ? match.path + "/manifest.json"
                                : match.path);
        std::ranges::sort(files, detail::Utf16Less{});
        const auto repeated = std::ranges::unique(files);
        files.erase(repeated.begin(), repeated.end());
        return files;
    });
}
MapResult<std::optional<std::string>> heading_of(std::string_view markdown) noexcept {
    return detail::checked(heading, markdown);
}
MapResult<std::optional<std::string>> frontmatter_title_of(std::string_view markdown) noexcept {
    return detail::checked(frontmatter_title, markdown);
}
MapResult<js::Regex> glob_to_regexp(std::string_view glob) noexcept {
    return detail::checked(glob_pattern, glob);
}
} // namespace anatomia::map
