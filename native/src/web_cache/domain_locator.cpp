#include "web_cache/domain_locator.hpp"

#include "core/analyze.hpp"
#include "frameworks/scan_text.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::web_cache {
namespace {
namespace scan = frameworks::scan;
using Rows = std::vector<DomainFunction>;

// Every function by anchor, and by its position in the repository.
struct Occurrences {
    std::unordered_map<std::string, Rows> by_anchor;
    std::unordered_map<std::string, Rows> by_location;
};

Occurrences index_functions(const core::AnalysisContext& ctx, const LocatorCommentMap& comments) {
    Occurrences result;
    for (const auto& fn : ctx.functions) {
        if (!fn.id || fn.id->value.empty()) continue;
        DomainFunction row;
        row.anchor = fn.id->value;
        row.name = fn.name;
        row.path = locator_path(ctx, fn.source_range.file_path);
        row.line = fn.source_range.start.line;
        const auto key = location_key(row.path, row.line);
        if (const auto comment = comments.find(key); comment != comments.end())
            row.comment = comment->second;
        result.by_anchor[row.anchor].push_back(row);
        result.by_location[key].push_back(std::move(row));
    }
    return result;
}

// Knowledge symbol ids differ from source anchors, so an approved correspondence supplies a
// location. Only an unambiguous exact match lands.
const DomainFunction* matched(const Occurrences& all, const SourceRef& symbol) {
    if (!symbol.line) return nullptr;
    auto path = symbol.file;
    std::ranges::replace(path, '\\', '/');
    const auto rows = all.by_location.find(location_key(path, *symbol.line));
    if (rows == all.by_location.end() || rows->second.size() != 1) return nullptr;
    return &rows->second.front();
}

// Keep the last row of each occurrence, in source order.
Rows unique(const Rows& rows) {
    lapilli::OrderedMap<std::string, DomainFunction> by_occurrence;
    for (const auto& row : rows)
        by_occurrence.set(row.anchor + '\0' + location_key(row.path, row.line), row);
    Rows result;
    result.reserve(by_occurrence.size());
    for (auto& [key, row] : by_occurrence) result.push_back(std::move(row));
    std::ranges::stable_sort(result, [](const DomainFunction& a, const DomainFunction& b) {
        if (const int order = scan::compare(a.path, b.path); order != 0) return order < 0;
        if (a.line != b.line) return a.line < b.line;
        return scan::compare(a.anchor, b.anchor) < 0;
    });
    return result;
}

LocatedDomain locate(const Occurrences& all, const BusinessDomain& domain) {
    std::vector<std::string> refs;
    for (const auto& ref : domain.spec_refs) refs.push_back(ref.id);
    Rows rows;
    for (const auto& relation : domain.program_domains)
        for (const auto& symbol : relation.code_symbols)
            if (const auto* row = matched(all, symbol)) {
                rows.push_back(*row);
                rows.back().spec_refs = refs;
            }
    return {domain.id, DomainLayer::Business, domain.name, unique(rows)};
}

LocatedDomain locate(const Occurrences& all, const ProgramDomainDetail& domain) {
    lapilli::OrderedSet<std::string> clauses;
    for (const auto& owner : domain.business_domains)
        for (const auto& clause : owner.evidence.spec_clauses) clauses.add(clause.id);
    auto refs = clauses.values();
    std::ranges::stable_sort(refs, lapilli::text::JsLess{});
    Rows rows;
    for (const auto& id : domain.code_symbol_ids) {
        const auto found = all.by_anchor.find(id);
        if (found == all.by_anchor.end()) continue;
        for (const auto& row : found->second) {
            rows.push_back(row);
            rows.back().spec_refs = refs;
        }
    }
    return {domain.id, DomainLayer::Program, domain.id, unique(rows)};
}
} // namespace

std::string_view to_string(DomainLayer layer) noexcept {
    return layer == DomainLayer::Business ? "business" : "program";
}

std::string location_key(std::string_view path, std::size_t line) {
    std::string key{path};
    key += '\0';
    return key + std::to_string(line);
}

std::string locator_path(const core::AnalysisContext& ctx, std::string_view file) {
    if (scan::path::is_absolute(file)) return scan::relative(ctx.repo_path, file);
    std::string path{file};
    std::ranges::replace(path, '\\', '/');
    return path;
}

std::vector<LocatedDomain> build_domain_locator(const core::AnalysisContext& ctx,
                                                const BusinessDomainView& business,
                                                const ProgramDomainView& program,
                                                const LocatorCommentMap& comments) {
    const auto all = index_functions(ctx, comments);
    std::vector<LocatedDomain> domains;
    for (const auto& domain : business.domains) domains.push_back(locate(all, domain));
    for (const auto& layer : program.layers)
        for (const auto& domain : layer.domains) domains.push_back(locate(all, domain));
    std::ranges::stable_sort(domains, [](const LocatedDomain& a, const LocatedDomain& b) {
        if (a.layer != b.layer) return a.layer < b.layer;
        return scan::compare(a.id, b.id) < 0;
    });
    return domains;
}

} // namespace anatomia::web_cache
