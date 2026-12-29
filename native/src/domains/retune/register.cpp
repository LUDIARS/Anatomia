#include "domains/retune/register.hpp"

#include "domains/core/ontology.hpp"
#include "domains/retune/artifacts.hpp"
#include "domains/retune/grouping.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <exception>
#include <set>
#include <utility>

namespace anatomia::domains::retune {

const std::string_view ontology_dir_rel = kCommittedOntologyDirRel;

// Join the exact registration lines including optional names and the unassigned sample.
std::string render_taxonomy_md(const Taxonomy& taxonomy) {
    std::vector<std::string> lines{
        "# ドメイン taxonomy: " + taxonomy.project, "",
        "自己調整パイプライン（[domain-retune](./domain-retune.md)）が生成。反復 " +
            std::to_string(taxonomy.iterations) + " 回。",
        "このファイルは生成物。手で編集せず `npm run retune` で再生成する。", ""};
    for (const auto& domain : taxonomy.domains) {
        lines.push_back("## " + domain.name);
        lines.emplace_back();
        lines.push_back(domain.description.empty() ? "(説明なし)" : domain.description);
        lines.emplace_back();
        for (const auto& module : domain.modules) {
            std::string patterns = lapilli::text::js_join(module.paths, ", ");
            if (module.names && !module.names->empty()) {
                patterns += "; names: " + lapilli::text::js_join(*module.names, ", ");
            }
            lines.push_back("- **" + module.name + "** — " + module.description +
                            "  `paths: " + patterns + "`");
        }
        lines.emplace_back();
    }
    if (taxonomy.unassigned && taxonomy.unassigned->count) {
        lines.push_back("## 未割当 (" + std::to_string(taxonomy.unassigned->count) + ")");
        lines.emplace_back();
        lines.push_back("どのモジュールにも属さないノード（次回反復/人間判断の対象）:");
        lines.emplace_back();
        for (const auto& item : taxonomy.unassigned->sample) lines.push_back("- " + item);
        lines.emplace_back();
    }
    return lapilli::text::js_join(lines, "\n");
}

namespace {
namespace fs = std::filesystem;

Json encode_definition(const DomainDef& def) {
    Json filters = Json::array();
    for (const auto& filter : def.membership.value()) {
        if (filter.path_pattern) filters.push_back({{"pathPattern", *filter.path_pattern}});
        if (filter.name_pattern) filters.push_back({{"namePattern", *filter.name_pattern}});
    }
    return {{"name", def.name},
            {"description", def.description},
            {"presetRules", Json::array()},
            {"templateRules", Json::array()},
            {"membership", std::move(filters)},
            {"cardTemplate", def.card_template.value()}};
}

// unlink() in the original never removes directories or recursively clears a tree.
void remove_stale(const fs::path& dir, const std::set<std::string>& wanted) {
    for (const auto& name : detail::entries(dir)) {
        if (!name.ends_with(".domain.json") || wanted.contains(name)) continue;
        const auto path = dir / lapilli::fs::from_utf8(name);
        std::error_code error;
        const auto type = fs::symlink_status(path, error);
        if (fs::is_regular_file(type) || fs::is_symlink(type)) fs::remove(path, error);
    }
}

RegisterResult persist(std::string_view root, const Taxonomy& taxonomy,
                       const std::vector<DomainDef>& defs) {
    const auto dir = detail::directory(root, ontology_dir_rel);
    const auto tax =
        detail::child(detail::directory(root, "spec/data"), taxonomy.project + ".taxonomy.json");
    const auto doc = detail::child(detail::directory(root, "spec/feature"),
                                   "domain-taxonomy." + taxonomy.project + ".md");
    RegisterResult result{{}, lapilli::fs::to_utf8(dir)};
    std::set<std::string> wanted;
    std::vector<fs::path> targets;
    for (const auto& def : defs) {
        const auto name = def.name + ".domain.json";
        targets.push_back(detail::child(dir, name));
        wanted.insert(name);
        result.written.push_back(std::string(ontology_dir_rel) + "/" + name);
    }
    fs::create_directories(dir);
    fs::create_directories(tax.parent_path());
    fs::create_directories(doc.parent_path());
    remove_stale(dir, wanted);
    for (std::size_t i = 0; i < defs.size(); ++i)
        detail::write_json(targets[i], encode_definition(defs[i]));
    detail::write_json(tax, detail::encode_taxonomy(taxonomy));
    lapilli::fs::write_file_atomic(doc, render_taxonomy_md(taxonomy) + "\n");
    result.written.push_back("spec/data/" + taxonomy.project + ".taxonomy.json");
    result.written.push_back("spec/feature/domain-taxonomy." + taxonomy.project + ".md");
    return result;
}
} // namespace

Expected<RegisterResult, RetuneDiagnostic> register_taxonomy(std::string_view repo_path,
                                                             const Taxonomy& taxonomy) {
    const auto defs = taxonomy_to_domain_defs(taxonomy);
    if (!defs) return Unexpected(defs.error());
    try {
        return persist(repo_path, taxonomy, *defs);
    } catch (const std::exception& error) {
        return Unexpected(RetuneDiagnostic{RetuneError::FileSystem, error.what()});
    }
}

} // namespace anatomia::domains::retune
