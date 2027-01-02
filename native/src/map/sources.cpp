#include "map/sources.hpp"

#include "domains/authoring/store.hpp"
#include "domains/core/ontology.hpp"
#include "domains/program/config.hpp"
#include "map/aliases.hpp"
#include "map/content_sources.hpp"
#include "map/detail.hpp"
#include "map/links.hpp"
#include "map/path_hints.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <map>
#include <system_error>

namespace anatomia::map {
namespace {
namespace fs = std::filesystem;
using Strings = std::vector<std::string>;
constexpr std::size_t kMaxDescription = 400;

// The paths and documents that one core domain claims, with the document to display.
struct CorePathOwner {
    std::string domain;
    Strings paths;
    Strings specs;
    std::optional<std::string> spec;
};

void append_unique(Strings& out, std::string value) {
    if (!value.empty() && !std::ranges::contains(out, value)) out.push_back(std::move(value));
}

// toISOString() of the current time.
std::string iso_now() {
    const auto now =
        std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    return std::format("{:%FT%T}Z", now);
}

// The directory a layer glob covers: "renderer/mr/*" is "renderer/mr".
std::string rule_dir(std::string_view glob) {
    const auto last = glob.find_last_not_of('*');
    if (last != glob.npos && last + 1 < glob.size() && glob[last] == '/')
        glob = glob.substr(0, last);
    while (glob.ends_with('/')) glob.remove_suffix(1);
    return std::string{glob};
}

Strings layers_for(const domains::ProgramDomainConfig& config, std::span<const std::string> paths) {
    Strings out;
    for (const auto& rule : config.layers) {
        const auto dir = rule_dir(rule.glob);
        if (dir.empty()) continue;
        if (std::ranges::any_of(paths,
                                [&](const std::string& path) {
                                    return path == dir || path.starts_with(dir + "/") ||
                                           dir.starts_with(path + "/");
                                }) &&
            !std::ranges::contains(out, rule.layer))
            out.push_back(rule.layer);
    }
    std::ranges::sort(out, detail::Utf16Less{});
    return out;
}

// Headings and paths that leave the repository are not documents this map can own.
Strings spec_document_refs(const Strings& refs) {
    Strings out;
    for (const auto& raw : refs) {
        auto ref = lapilli::text::js_trim(raw);
        std::ranges::replace(ref, '\\', '/');
        if (ref.starts_with("./")) ref.erase(0, 2);
        const auto stem = detail::without_md(ref);
        if (stem.empty() || stem.size() == ref.size() || !is_safe_path_hint(ref)) continue;
        const auto units = lapilli::text::to_utf16(stem);
        if (std::ranges::none_of(units,
                                 [](char16_t c) { return c == u'#' || detail::is_space(c); }))
            out.push_back(std::move(ref));
    }
    return out;
}

CorePathOwner owner_from(const domains::EditableDomainDef& def) {
    CorePathOwner owner;
    owner.domain = def.definition->name;
    if (def.definition->membership)
        for (const auto& filter : *def.definition->membership) {
            if (!filter.path_pattern) continue;
            for (auto& hint : detail::require(path_hints_from_pattern(*filter.path_pattern))) {
                auto& target = hint.ends_with(".md") ? owner.specs : owner.paths;
                append_unique(target, std::move(hint));
            }
        }
    // Documents named in membership come first for display.
    for (auto& ref : spec_document_refs(def.spec_refs.value_or(Strings{})))
        append_unique(owner.specs, std::move(ref));
    const auto named = std::ranges::find_if(owner.specs, [&](const std::string& path) {
        return detail::without_md(detail::last_segment(path)) == owner.domain;
    });
    if (named != owner.specs.end())
        owner.spec = *named;
    else if (!owner.specs.empty())
        owner.spec = owner.specs.front();
    return owner;
}

// Bound by path, never by name similarity: the document decides the owner, then the directory.
const CorePathOwner* owner_of(const std::vector<CorePathOwner>& cores, const ContentEntry& entry) {
    const auto& document = entry.spec ? *entry.spec : entry.path;
    const CorePathOwner* best = nullptr;
    for (const auto& core : cores)
        if (std::ranges::contains(core.specs, document) &&
            (!best || detail::compare(core.domain, best->domain) < 0))
            best = &core;
    if (best) return best;
    std::size_t best_length = 0;
    for (const auto& core : cores) {
        std::optional<std::size_t> length;
        for (const auto& path : core.paths)
            if (path == entry.path || entry.path.starts_with(path + "/"))
                length = std::max(length.value_or(0), lapilli::text::js_length(path));
        if (!length) continue;
        if (!best || *length > best_length ||
            (*length == best_length && detail::compare(core.domain, best->domain) < 0)) {
            best = &core;
            best_length = *length;
        }
    }
    return best;
}

// The first line of a document that is neither a heading nor a table row.
std::string first_paragraph(std::string_view markdown) {
    std::string found;
    detail::each_line(markdown, [&](std::string_view line) {
        auto text = lapilli::text::js_trim(line);
        if (text.empty() || text.starts_with('#') || text.starts_with('|')) return false;
        if (text.starts_with('-') || text.starts_with('*'))
            text = lapilli::text::js_trim_start(std::string_view{text}.substr(1));
        found = lapilli::text::js_slice(text, 0, kMaxDescription);
        return true;
    });
    return found;
}

std::string spec_text(std::string_view repo_path, std::string_view rel) {
    return detail::read_text(lapilli::fs::from_utf8(repo_path) / lapilli::fs::from_utf8(rel))
        .value_or("");
}

// The fallback for a repository without a declaration: one entry per document with a heading.
std::vector<ContentEntry> spec_feature_headings(std::string_view repo_path) {
    Strings names;
    std::error_code error;
    const auto dir = lapilli::fs::from_utf8(repo_path) / lapilli::fs::from_utf8(kSpecFeatureRel);
    for (fs::directory_iterator it(dir, error); !error && it != fs::directory_iterator{};
         it.increment(error)) {
        auto name = lapilli::fs::to_utf8(it->path().filename());
        if (detail::text_value(js::to_lower(name)).ends_with(".md"))
            names.push_back(std::move(name));
    }
    std::ranges::sort(names, detail::Utf16Less{});
    std::vector<ContentEntry> out;
    for (const auto& name : names) {
        const auto rel = std::string{kSpecFeatureRel} + "/" + name;
        if (auto heading = detail::require(heading_of(spec_text(repo_path, rel))))
            out.push_back({std::move(*heading), rel, rel});
    }
    return out;
}

std::vector<ContentEntry> collect_contents(std::string_view repo_path, Strings& notes) {
    const auto declared = detail::require(load_content_sources(repo_path));
    if (declared.error) notes.push_back(*declared.error);
    if (declared.rules && !declared.rules->empty())
        return detail::require(collect_content_entries(repo_path, *declared.rules));
    notes.push_back(std::string{kContentSourcesRel} + " が無いため " +
                    std::string{kSpecFeatureRel} + "/*.md の H1 で代替しました。");
    return spec_feature_headings(repo_path);
}

// Two records with one domain, the same paths and the same document are one thing. The shorter
// name wins, since it is the one a person types, and keeps both spellings.
void dedupe_content(std::vector<DomainMapRecord>& records) {
    std::map<TextKey, std::size_t> by_key;
    std::vector<bool> discarded(records.size());
    for (auto left = records.size(); left > 0; --left) {
        const auto at = left - 1;
        const auto& record = records.at(at);
        if (record.kind != DomainMapKind::Content || !record.core_domain) continue;
        const TextKey key{lapilli::json::stringify(
            {*record.core_domain, record.paths,
             record.spec ? lapilli::Json(*record.spec) : lapilli::Json(nullptr)})};
        const auto [kept, first] = by_key.try_emplace(key, at);
        if (first) continue;
        const bool shorter = lapilli::text::js_length(records.at(kept->second).name) <
                             lapilli::text::js_length(record.name);
        const auto loser = shorter ? at : kept->second;
        const auto winner = shorter ? kept->second : at;
        auto& aliases = records.at(winner).aliases;
        for (const auto& alias : records.at(loser).aliases)
            if (!std::ranges::contains(aliases, alias)) aliases.push_back(alias);
        std::ranges::sort(aliases, detail::Utf16Less{});
        discarded.at(loser) = true;
        kept->second = winner;
    }
    std::vector<DomainMapRecord> unique;
    for (std::size_t at = 0; at < records.size(); ++at)
        if (!discarded.at(at)) unique.push_back(std::move(records.at(at)));
    records = std::move(unique);
}

// One build of one project, accumulating its records and diagnostics.
class Builder {
public:
    Builder(const MapProjectInput& project, const BuildProjectMapOptions& options)
        : project_(project), options_(options) {
        out_.project = project.id;
    }

    [[nodiscard]] ProjectDomainMap run() {
        const auto& roster = options_.roster;
        if (roster.codes.empty() && roster.error && !roster.error->empty())
            note("プロジェクト名の索引を取得できないため名前ベースのリンクを省きました (" +
                 *roster.error + ")。");
        auto ontology = project_.ontology_dir ? project_.ontology_dir
                                              : committed_ontology_dir(project_.root_path);
        if (ontology && ontology->empty()) ontology.reset();
        const auto defs =
            ontology ? load_defs(*ontology) : std::vector<domains::EditableDomainDef>{};
        if (!ontology) note("spec/domains が無いためコアドメインを索引していません。");
        load_layers();
        for (const auto& def : defs)
            if (def.definition->role.value_or(domains::DomainRole::Semantic) ==
                domains::DomainRole::Semantic)
                add_core(def);
        for (const auto& entry : collect_contents(project_.root_path, out_.notes))
            add_content(entry);
        dedupe_content(out_.records);
        add_layers();
        out_.built_at = options_.now ? options_.now() : iso_now();
        out_.source_key =
            options_.source_key
                ? *options_.source_key
                : detail::require(compute_map_source_key(project_.root_path, ontology));
        out_.roster_key = detail::require(project_codes_key(roster));
        std::ranges::stable_sort(out_.records, [](const auto& a, const auto& b) {
            return a.kind != b.kind ? a.kind < b.kind : detail::compare(a.name, b.name) < 0;
        });
        return std::move(out_);
    }

private:
    void note(std::string text) { out_.notes.push_back(std::move(text)); }

    static std::vector<domains::EditableDomainDef> load_defs(const std::string& dir) {
        auto defs = domains::load_editable_domains(dir, {.skip_invalid = true});
        if (!defs) throw std::runtime_error(defs.error().message);
        return std::move(defs).value();
    }

    void load_layers() {
        auto loaded = domains::load_program_domain_config_with_presence(project_.root_path);
        if (!loaded) note(".anatomia/layers.json を読めません: " + loaded.error().message);
        if (!loaded || !loaded->present)
            note(".anatomia/layers.json が無いためプログラムドメインは空です。");
        if (loaded) layers_ = std::move(loaded).value().config;
    }

    void add_core(const domains::EditableDomainDef& def) {
        auto owner = owner_from(def);
        const auto& [name, description] = std::tie(owner.domain, def.definition->description);
        DomainMapRecord record;
        record.project = project_.id;
        record.kind = DomainMapKind::CoreDomain;
        record.name = name;
        record.aliases = detail::require(alias_keys(std::span(&name, 1)));
        record.core_domain = name;
        record.program_domains = layers_for(layers_, owner.paths);
        record.paths = owner.paths;
        record.spec = owner.spec;
        record.links = links_in(name + " " + description);
        record.description = description;
        out_.records.push_back(std::move(record));
        cores_.push_back(std::move(owner));
    }

    void add_content(const ContentEntry& entry) {
        const auto* owner = owner_of(cores_, entry);
        DomainMapRecord record;
        record.project = project_.id;
        record.kind = DomainMapKind::Content;
        record.name = entry.name;
        Strings names{entry.name};
        if (!entry.path.ends_with(".md")) append_unique(record.paths, entry.path);
        record.spec = entry.spec;
        if (owner) {
            names.push_back(owner->domain);
            record.core_domain = owner->domain;
            for (const auto& path : owner->paths) append_unique(record.paths, path);
            if (!record.spec) record.spec = owner->spec;
        }
        record.aliases = detail::require(alias_keys(names));
        record.program_domains = layers_for(layers_, record.paths);
        const auto text = record.spec ? spec_text(project_.root_path, *record.spec) : "";
        record.links = links_in(entry.name + " " + text);
        record.description = first_paragraph(text);
        out_.records.push_back(std::move(record));
    }

    void add_layers() {
        lapilli::OrderedMap<TextKey, Strings> dirs;
        for (const auto& rule : layers_.layers) {
            auto dir = rule_dir(rule.glob);
            if (dir.empty()) continue;
            if (!dirs.has({rule.layer})) dirs.set({rule.layer}, {});
            append_unique(*dirs.get({rule.layer}), std::move(dir));
        }
        std::vector<std::pair<TextKey, Strings>> sorted(dirs.begin(), dirs.end());
        std::ranges::stable_sort(sorted, [](const auto& a, const auto& b) {
            return detail::compare(a.first.text, b.first.text) < 0;
        });
        for (auto& [layer, paths] : sorted) {
            std::ranges::sort(paths, detail::Utf16Less{});
            DomainMapRecord record;
            record.project = project_.id;
            record.kind = DomainMapKind::ProgramDomain;
            record.name = layer.text;
            record.aliases = detail::require(alias_keys(std::span(&layer.text, 1)));
            record.program_domains = {layer.text};
            record.paths = std::move(paths);
            out_.records.push_back(std::move(record));
        }
    }

    [[nodiscard]] std::vector<DomainMapLink> links_in(const std::string& text) const {
        return detail::require(extract_links(text, options_.roster.codes, project_.id));
    }

    const MapProjectInput& project_;
    const BuildProjectMapOptions& options_;
    domains::ProgramDomainConfig layers_;
    std::vector<CorePathOwner> cores_;
    ProjectDomainMap out_;
};
} // namespace

std::optional<std::string> committed_ontology_dir(std::string_view repo_path) {
    auto dir = domains::resolve_committed_ontology_dir(repo_path);
    return dir ? std::move(dir).value() : std::nullopt;
}
MapResult<ProjectDomainMap> build_project_domain_map(
    const MapProjectInput& project, const BuildProjectMapOptions& options) noexcept {
    return detail::checked([&] { return Builder{project, options}.run(); });
}
MapResult<Strings> layers_for_paths(const domains::ProgramDomainConfig& config,
                                    std::span<const std::string> paths) noexcept {
    return detail::checked(layers_for, config, paths);
}
} // namespace anatomia::map
