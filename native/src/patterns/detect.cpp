#include "patterns/detect.hpp"

#include "domains/core/detect.hpp"
#include "patterns/scan.hpp"

#include <array>

namespace anatomia::patterns {
detail::Ownership detail::ownership(std::span<const domains::DetectionResult> results) {
    Ownership out;
    for (const auto& d : results) {
        if (d.role == domains::DomainRole::Policy) continue;
        for (const auto& anchor : d.implementors) out[anchor].insert(d.domain);
    }
    return out;
}
namespace {
using detail::Kind;
using detail::Names;
namespace scan = frameworks::scan;
using Functions = std::vector<const FunctionNode*>;
using Actions = std::set<std::pair<std::string, std::string>>;
using Ranges = std::map<std::string, Functions>;

void add_owners(Names& out, const FunctionNode& fn, const detail::Ownership& owners) {
    const auto it = owners.find(*fn.id);
    if (it != owners.end()) out.insert(it->second.begin(), it->second.end());
}

Names owners_for(const Functions& functions, const detail::Ownership& owners,
                 const std::string& type, bool require_single) {
    const bool typed = !type.empty() && std::ranges::any_of(functions, [&](const auto* fn) {
        return fn->enclosing_type == type;
    });
    Names result;
    for (const auto* fn : functions)
        if (!typed || fn->enclosing_type == type) add_owners(result, *fn, owners);
    if (!typed && require_single && result.size() != 1) result.clear();
    return result;
}
bool more_specific(const FunctionNode& a, const FunctionNode& b) {
    const auto& left = a.source_range;
    const auto& right = b.source_range;
    const auto x = left.end.line - left.start.line;
    const auto y = right.end.line - right.start.line;
    if (x != y) return x < y;
    if (left.start.line != right.start.line) return left.start.line > right.start.line;
    return scan::compare(a.id->value, b.id->value) < 0;
}
Names domains_at(const detail::Use& use, const Functions& functions,
                 const detail::Ownership& owners) {
    const FunctionNode* best = nullptr;
    for (const auto* fn : functions) {
        const auto& range = fn->source_range;
        if (use.line >= range.start.line && use.line <= range.end.line &&
            (!best || more_specific(*fn, *best)))
            best = fn;
    }
    if (!best) return owners_for(functions, owners, use.enclosing, true);
    Names result;
    add_owners(result, *best, owners);
    return result;
}

void add_facades(std::vector<detail::Declaration>& declarations, const ScanOptions& options) {
    if (!options.class_fan_out) return;
    Names names;
    for (const auto& item : declarations) names.insert(item.item.name);
    for (const auto& [name, info] : *options.class_fan_out) {
        if (names.contains(name) || 12 > info.distinct_callees || 2 > info.callee_domains) continue;
        const auto reason = "structural facade: aggregates " +
                            std::to_string(info.distinct_callees) + " outgoing calls across " +
                            std::to_string(info.callee_domains) + " domains";
        AccessPattern item{name, info.file, info.line, Kind::Facade, reason, {}, {}};
        for (const auto& owner : info.caller_domains) item.accessors.push_back({owner, "calls"});
        declarations.push_back({std::move(item), {}, true});
    }
}

void add_accessors(detail::Declaration& decl, const detail::Evidence& evidence, Ranges& ranges,
                   const detail::Ownership& owners) {
    auto& item = decl.item;
    Actions actions;
    if (decl.preset) {
        for (const auto& action : item.accessors) actions.emplace(action.domain, action.access);
        item.accessors.clear();
    } else {
        const bool network = item.kind == Kind::Network;
        if (network) {
            const auto names = owners_for(ranges[decl.source], owners, item.name, false);
            for (const auto& name : names) actions.emplace(name, "calls");
        }
        for (const auto& use : network ? evidence.network_refs : evidence.uses) {
            if (use.name != item.name) continue;
            for (const auto& name : domains_at(use, ranges[use.path], owners))
                actions.emplace(name, use.access);
        }
    }
    for (const auto& [name, action] : actions) item.accessors.push_back({name, action});
    std::stable_sort(item.accessors.begin(), item.accessors.end(),
                     [](const auto& a, const auto& b) {
                         const auto order = scan::compare(a.domain, b.domain);
                         return order != 0 ? order < 0 : scan::compare(a.access, b.access) < 0;
                     });
}
} // namespace

std::string_view to_string(PatternError error) noexcept {
    switch (error) {
        case PatternError::Source: return "source";
        case PatternError::Pattern: return "pattern";
        case PatternError::Graph: return "graph";
    }
    return "access pattern";
}

Expected<std::vector<AccessPattern>, PatternError> scan_for_patterns(
    std::span<const ScanFile> files, std::span<const FunctionNode> functions,
    std::span<const domains::DetectionResult> results, std::string_view repo_path,
    const ScanOptions& opts) {
    detail::Evidence evidence;
    detail::gather(evidence, files, repo_path);
    if (evidence.matcher.error) return Unexpected{PatternError::Pattern};
    add_facades(evidence.declarations, opts);
    Ranges ranges;
    for (const auto& fn : functions) {
        if (fn.id && !fn.id->value.empty()) ranges[fn.source_range.file_path].push_back(&fn);
    }
    const auto owners = detail::ownership(results);
    std::set<std::pair<Kind, std::string>> seen;
    std::vector<AccessPattern> out;
    for (auto& declaration : evidence.declarations) {
        auto& item = declaration.item;
        if (!seen.emplace(item.kind, item.name).second) continue;
        add_accessors(declaration, evidence, ranges, owners);
        out.push_back(std::move(item));
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        constexpr std::array<std::string_view, 4> kNames{"singleton", "service-locator", "facade",
                                                         "network"};
        const auto order = scan::compare(kNames.at(static_cast<std::size_t>(a.kind)),
                                         kNames.at(static_cast<std::size_t>(b.kind)));
        return order != 0 ? order < 0 : scan::compare(a.name, b.name) < 0;
    });
    return out;
}
} // namespace anatomia::patterns
