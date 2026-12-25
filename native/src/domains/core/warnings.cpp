// @spec ドメイン検出（G3）
#include "domains/core/warnings.hpp"

#include <lapilli/fs.hpp>

#include <algorithm>
#include <filesystem>
namespace anatomia::domains {
std::optional<std::size_t> load_expected_taxonomy_domain_count(
    std::string_view repo_path) noexcept {
    try {
        const auto dir = lapilli::fs::from_utf8(repo_path) / "spec" / "data";
        std::vector<std::string> files;
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            const auto name = lapilli::fs::to_utf8(entry.path().filename());
            if (name.ends_with(".taxonomy.json")) files.push_back(name);
        }
        if (files.empty()) return {};
        const auto path = dir / lapilli::fs::from_utf8(*std::ranges::min_element(files));
        const auto data = lapilli::json::parse(lapilli::fs::read_file_or_throw(path, 0x1fffffe8));
        if (data.contains("domains") && data.at("domains").is_array())
            return data.at("domains").size();
    } catch (const std::exception&) {
        return {};
    }
    return {};
}
// Compare semantic coverage with taxonomy size, then apply the analysis-only fallback.
DomainHealthSummary assess_domain_health(const DomainHealthInput& input) {
    DomainHealthSummary result;
    result.detected_domains = input.domains.size();
    for (const auto& def : builtin_domains)
        if (def.role != DomainRole::Policy) ++result.builtin_domains;
    result.detected_curated_domains =
        result.detected_domains - std::min(result.builtin_domains, result.detected_domains);
    for (const auto& entry : input.domains)
        if (!entry.implementors.empty()) ++result.active_domains;
    result.expected_curated_domains = load_expected_taxonomy_domain_count(input.repo_path);
    result.function_count = input.functions.size();
    const auto count = result.expected_curated_domains.value_or(0);
    DomainWarning warning;
    static_cast<DomainHealthCounts&>(warning.details) = result;
    if (count > 0) {
        warning.details.threshold = count / 2 + count % 2;
        if (result.detected_curated_domains >= warning.details.threshold) return result;
        warning.details.source = DomainWarning::Source::Taxonomy;
        if (result.detected_domains > 0) warning.code = DomainWarningCode::DomainCountLowVsTaxonomy;
        warning.message = "Only " + std::to_string(result.detected_curated_domains) +
                          " curated domains were detected, but " + std::to_string(count) +
                          " are present in the taxonomy. The project may be using a stale/missing "
                          "ontology directory, or domain detection may have failed.";
    } else {
        if (20 > result.function_count || result.detected_domains != 0) return result;
        warning.details.threshold = 1;
        warning.message = "No semantic domains were detected for a project with " +
                          std::to_string(result.function_count) +
                          " functions, so every function is unassigned. Builtin policies are never "
                          "semantic domains, so this is expected until the project supplies its "
                          "own domain ontology/taxonomy.";
    }
    result.warnings.push_back(std::move(warning));
    return result;
}
} // namespace anatomia::domains
