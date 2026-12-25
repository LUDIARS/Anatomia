#include "domains/retune/register.hpp"

#include "domains/core/ontology.hpp"

#include <lapilli/text.hpp>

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

} // namespace anatomia::domains::retune
