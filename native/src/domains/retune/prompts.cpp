#include "domains/retune/prompts.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <ranges>
#include <utility>

namespace anatomia::domains::retune {
namespace {

using lapilli::text::js_join;
using Lines = std::vector<std::string>;
constexpr auto kJsonShape = "Return ONLY JSON (no prose, no code fence). Shape:";

std::string directory_list(std::span<const DirStat> dirs) {
    Lines lines;
    for (const auto& dir : dirs) {
        lines.push_back("- " + dir.dir + "  (" + std::to_string(dir.node_count) + " fns, weight " +
                        lapilli::json::number_to_js_string(dir.total_size) + "; e.g. " +
                        js_join(dir.representatives, ", ") + ")");
    }
    return js_join(lines, "\n");
}

std::string finish(Lines lines, const std::string& shape) {
    lines.insert(lines.end(), {"", kJsonShape, shape});
    return js_join(lines, "\n");
}

std::string drift_line(const DomainReviewDriftFinding& finding) {
    Lines votes;
    for (const auto& vote : finding.votes)
        votes.push_back(vote.domain + ":" + std::to_string(vote.count));
    return "- boundary drift: " + finding.name + " (" + finding.file + ":" +
           std::to_string(finding.line) + ") assigned=" + finding.domain +
           " neighbours-suggest=" + finding.suggested + " (votes " + js_join(votes, ", ") + ")";
}

} // namespace

std::string step1_prompt(std::string_view project, std::string_view purpose,
                         std::span<const std::string> spec_headings, std::span<const DirStat> dirs,
                         std::span<const std::string> screens) {
    Lines headings;
    for (const auto& title : spec_headings | std::views::take(60)) headings.push_back("- " + title);
    Lines lines{
        "You are designing the DOMAIN taxonomy for the codebase \"" + std::string(project) + "\".",
        "A \"domain\" is a top-level purpose area (what the code is FOR). A \"module\" is a",
        "cohesive sub-area inside a domain. Base the taxonomy on the project's PURPOSE",
        "and its spec, not on incidental file layout.",
        "",
        "## Purpose (README/DESIGN excerpt)",
        lapilli::text::js_slice(purpose, 0, 3000),
        "",
        "## spec/feature headings",
        js_join(headings, "\n"),
        "",
        "## Source directories (module candidates, heaviest first)",
        directory_list(dirs.first(std::min<std::size_t>(dirs.size(), 40)))};
    if (!screens.empty()) {
        lines.insert(lines.end(),
                     {"", "## Detected UI screens (auto-learned screen composition)",
                      "Consider whether a screen/UI-flow domain belongs in the taxonomy."});
        for (const auto& screen : screens | std::views::take(30)) lines.push_back(screen);
    }
    lines.insert(
        lines.end(),
        {"", "Decide 4–8 domains, each with 1–4 module hints. Use concise kebab-case names.",
         kJsonShape,
         R"({"domains":[{"name":"...","description":"...","moduleHints":[{"name":"...","description":"..."}]}]})"});
    return js_join(lines, "\n");
}

std::string step2_prompt(std::span<const DomainSkeleton> domains, std::span<const DirStat> dirs) {
    Lines skeleton;
    for (const auto& domain : domains) {
        Lines hints;
        for (const auto& hint : domain.module_hints)
            hints.push_back(hint.name + " (" + hint.description + ")");
        skeleton.push_back("- domain \"" + domain.name + "\": " + domain.description +
                           "\n  modules: " + js_join(hints, "; "));
    }
    return finish(
        {"Assign each source directory of the codebase to the BEST-FIT domain + module",
         "from the taxonomy skeleton below. If a directory does not clearly fit any",
         "module, set \"module\" to \"\" (it will be handled separately). You MAY introduce",
         "a new module name under an existing domain when a directory clearly belongs to",
         "the domain but no listed module fits.", "", "## Taxonomy skeleton",
         js_join(skeleton, "\n"), "", "## Directories", directory_list(dirs)},
        R"({"assignments":[{"dir":"src/...","domain":"...","module":"...","confidence":0.0}]})");
}

std::string step3_prompt(std::span<const DomainSkeleton> domains,
                         std::span<const DirStat> leftovers) {
    Lines names;
    for (const auto& domain : domains) names.push_back(domain.name);
    return finish(
        {"These source directories were NOT confidently assigned to any module:",
         directory_list(leftovers), "", "Existing domains: " + js_join(names, ", ") + ".", "",
         "Propose new modules that GROUP these leftover directories (a module may cover",
         "several related directories). Attach each new module to an existing domain when",
         "it fits, else to a new domain named \"misc\" (or a better umbrella). Do not leave",
         "a directory out — every leftover directory must land in exactly one module."},
        R"({"groups":[{"domain":"...","module":"...","description":"...","dirs":["src/..."]}]})");
}

// Select both ends of a suggested move and preserve the review's evidence order.
std::vector<std::string> review_evidence_section(const DomainReviewSummary* review,
                                                 std::span<const std::string> domain_names) {
    if (!review) return {};
    const auto wanted = [domain_names](const auto& name) {
        return std::ranges::find(domain_names, name) != domain_names.end();
    };
    Lines lines;
    for (const auto& domain : review->domains) {
        if (!wanted(domain.domain)) continue;
        const auto cohesion =
            domain.cohesion ? lapilli::js_math::js_to_fixed(*domain.cohesion, 2) : "n/a";
        lines.push_back("- domain \"" + domain.domain + "\": cohesion " + cohesion + " (internal " +
                        std::to_string(domain.internal_edges) + " / boundary " +
                        std::to_string(domain.boundary_edges) + " calls edges)");
    }
    for (const auto& finding : review->boundary_drift) {
        if (!wanted(finding.domain) && !wanted(finding.suggested)) continue;
        lines.push_back(drift_line(finding));
    }
    for (const auto& finding : review->overlap) {
        if (!std::ranges::any_of(finding.domains, wanted)) continue;
        lines.push_back("- overlap: " + finding.name + " (" + finding.file + ":" +
                        std::to_string(finding.line) + ") claimed by [" +
                        js_join(finding.domains, ", ") + "]");
    }
    if (!lines.empty()) {
        lines.insert(lines.begin(),
                     {"", "## Domain review evidence (deterministic structural review)",
                      "Use these measured facts when deciding:"});
    }
    return lines;
}

std::string step5_prompt(const DomainPlan& domain, const DomainReviewSummary* review) {
    Lines modules;
    for (const auto& module : domain.modules) {
        modules.push_back("- " + module.name + ": " + module.description +
                          " [paths: " + js_join(module.paths, ", ") + "]");
    }
    Lines lines{"The domain \"" + domain.name + "\" has " + std::to_string(domain.modules.size()) +
                    " modules,",
                "which is too many for one domain. Split it into 2–3 cohesive sub-domains,",
                "partitioning its modules (every module goes to exactly one sub-domain).",
                "",
                "## Modules",
                js_join(modules, "\n")};
    const auto evidence = review_evidence_section(review, std::array{domain.name});
    lines.insert(lines.end(), evidence.begin(), evidence.end());
    return finish(
        std::move(lines),
        R"({"subdomains":[{"name":"...","description":"...","modules":["moduleName"]}]})");
}

std::string step6_prompt(std::span<const SmallModule> small_modules,
                         const DomainReviewSummary* review) {
    Lines modules;
    Lines names;
    for (const auto& module : small_modules) {
        modules.push_back("- " + module.name + " (domain " + module.domain + ", " +
                          std::to_string(module.node_count) + " fns): " + module.description);
        names.push_back(module.domain);
    }
    Lines lines{"These modules are very small (few functions each). Propose merges that combine",
                "related tiny modules into a single larger module. Only merge modules that are",
                "genuinely related; leave a module alone (omit it) if no good merge exists.",
                "Merge only WITHIN the same domain.",
                "",
                "## Small modules",
                js_join(modules, "\n")};
    const auto evidence = review_evidence_section(review, names);
    lines.insert(lines.end(), evidence.begin(), evidence.end());
    return finish(
        std::move(lines),
        R"({"merges":[{"domain":"...","into":"newOrExistingModuleName","description":"...","modules":["a","b"]}]})");
}

} // namespace anatomia::domains::retune
