#include "domains/view/view.hpp"

#include "common/json_records.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace anatomia::domains {
namespace {
constexpr std::size_t kMaxSpecRefs = 5;
constexpr std::size_t kExcerptLength = 240;

// The set that \s matches in JavaScript.
bool is_space(char16_t unit) {
    return (unit >= 0x09 && unit <= 0x0d) || unit == 0x20 || unit == 0xa0 || unit == 0x1680 ||
           (unit >= 0x2000 && unit <= 0x200a) || unit == 0x2028 || unit == 0x2029 ||
           unit == 0x202f || unit == 0x205f || unit == 0x3000 || unit == 0xfeff;
}

// Collapse whitespace and cut a clause body to a short excerpt.
std::string excerpt_of(std::string_view text) {
    std::u16string flat;
    for (const char16_t unit : lapilli::text::to_utf16(text)) {
        if (!is_space(unit))
            flat.push_back(unit);
        else if (!flat.empty() && flat.back() != u' ')
            flat.push_back(u' ');
    }
    if (flat.ends_with(u' ')) flat.pop_back();
    if (flat.size() <= kExcerptLength) return lapilli::text::to_utf8(flat);
    flat.resize(kExcerptLength);
    return lapilli::text::to_utf8(flat) + "…";
}

// The strongest link of each clause among the anchors and files of one domain.
std::vector<DomainSpecRef> spec_refs(
    const DetectionResult& domain, std::span<const Link> links, const AnchorFiles& anchor_files,
    const std::unordered_map<std::string_view, const SpecClause*>& clauses) {
    std::unordered_set<std::string_view> sources;
    for (const auto& anchor : domain.implementors) {
        sources.insert(anchor.value);
        const auto file = anchor_files.find(anchor.value);
        if (file != anchor_files.end() && !file->second.empty()) sources.insert(file->second);
    }
    lapilli::OrderedMap<std::string, const Link*> best;
    for (const auto& link : links) {
        if (!sources.contains(link.from.value)) continue;
        const auto* const* previous = std::as_const(best).get(link.to);
        if (previous == nullptr || link.confidence > (*previous)->confidence)
            best.set(link.to, &link);
    }
    std::vector<DomainSpecRef> refs;
    for (const auto& [id, link] : best) {
        const auto clause = clauses.find(id);
        if (clause == clauses.end()) continue;
        refs.push_back({id, clause->second->heading, clause->second->source_file,
                        excerpt_of(clause->second->text), link->confidence, link->evidence});
    }
    std::ranges::stable_sort(refs, std::ranges::greater{}, &DomainSpecRef::confidence);
    if (refs.size() > kMaxSpecRefs) refs.resize(kMaxSpecRefs);
    return refs;
}

std::optional<std::string> describe(const std::vector<DomainSpecRef>& refs) {
    if (refs.empty()) return std::nullopt;
    const auto& ref = refs.front();
    return ref.excerpt.empty() ? ref.heading : ref.heading + ": " + ref.excerpt;
}
} // namespace

Json encode(const DomainView& view) {
    auto implementors = Json::array();
    for (const auto& anchor : view.implementors) implementors.push_back(anchor.value);
    auto refs = Json::array();
    for (const auto& ref : view.spec_refs)
        refs.push_back({{"clauseId", ref.clause_id},
                        {"heading", ref.heading},
                        {"file", ref.file},
                        {"excerpt", ref.excerpt},
                        {"confidence", ref.confidence},
                        {"evidence", records::name(ref.evidence)}});
    return {{"domain", view.domain},
            {"implementorCount", view.implementor_count},
            {"conforms", view.conforms},
            {"violationCount", view.violation_count},
            {"implementors", std::move(implementors)},
            {"specRefs", std::move(refs)},
            {"description", view.description ? Json(*view.description) : Json(nullptr)}};
}

std::vector<DomainView> build_domain_view(std::span<const DetectionResult> domains,
                                          std::span<const Link> links,
                                          std::span<const SpecClause> clauses,
                                          const AnchorFiles& anchor_files) {
    std::unordered_map<std::string_view, const SpecClause*> by_id;
    for (const auto& clause : clauses) by_id.insert_or_assign(clause.id, &clause);
    std::vector<DomainView> views;
    for (auto& domain : semantic_detection_results(domains)) {
        if (domain.implementors.empty()) continue;
        DomainView view;
        view.domain = domain.domain;
        view.implementor_count = domain.implementors.size();
        view.conforms = domain.conforms;
        view.violation_count = domain.violations.size();
        view.spec_refs = spec_refs(domain, links, anchor_files, by_id);
        view.description = describe(view.spec_refs);
        view.implementors = std::move(domain.implementors);
        views.push_back(std::move(view));
    }
    std::ranges::stable_sort(views, std::ranges::greater{}, &DomainView::implementor_count);
    return views;
}

} // namespace anatomia::domains
