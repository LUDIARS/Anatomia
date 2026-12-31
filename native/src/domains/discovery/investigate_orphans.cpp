#include "domains/discovery/investigate_orphans.hpp"

#include "common/js/node_path.hpp"
#include "common/js/text.hpp"
#include "core/analyze.hpp"
#include "modules/evaluate.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/js_math.hpp>
#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <set>
#include <utility>

namespace anatomia::domains::discovery {
namespace {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif
using Locations = std::vector<OrphanFunctionLocation>;

std::string normalize_slashes(std::string_view text) {
    std::string result(text);
    std::ranges::replace(result, '\\', '/');
    return result;
}

std::string lower(std::string_view text) {
    auto result = js::to_lower(text);
    return result ? std::move(*result) : std::string(text);
}

// The prefix is matched without case, but the original spelling determines what is removed.
std::string repo_relative(std::string_view repo_path, std::string_view file_path) {
    auto prefix = normalize_slashes(repo_path);
    if (lapilli::text::js_length(prefix) > 1)
        while (prefix.ends_with('/')) prefix.pop_back();
    prefix.push_back('/');
    const auto file = normalize_slashes(file_path);
    if (lower(file).starts_with(lower(prefix))) {
        return lapilli::text::js_slice(file,
                                       static_cast<long long>(lapilli::text::js_length(prefix)));
    }
    const auto relative = path::relative(repo_path, file_path);
    return normalize_slashes(relative ? *relative : file);
}

bool location_less(const OrphanFunctionLocation& a, const OrphanFunctionLocation& b) {
    const auto compare = lapilli::text::js_compare;
    if (const int order = compare(a.file, b.file)) return order < 0;
    if (a.line != b.line) return a.line < b.line;
    if (a.end_line != b.end_line) return a.end_line < b.end_line;
    if (const int order = compare(a.anchor.value, b.anchor.value)) return order < 0;
    if (const int order = compare(a.name, b.name)) return order < 0;
    if (const int order = compare(a.signature, b.signature)) return order < 0;
    if (const int order = compare(a.signature_shape, b.signature_shape)) return order < 0;
    return compare(a.enclosing_type.value_or(""), b.enclosing_type.value_or("")) < 0;
}

OrphanFunctionLocation locate(const FunctionNode& node, std::string file) {
    return {node.id.value(),
            node.name,
            node.signature,
            node.signature_shape.value_or(""),
            node.enclosing_type,
            std::move(file),
            node.source_range.start.line + 1,
            node.source_range.end.line + 1};
}

// Hash the sorted records so equal evidence has one identity whatever produced it.
Expected<std::string, DiscoveryDiagnostic> hash_evidence(Locations functions) {
    std::ranges::stable_sort(functions, location_less);
    std::string text;
    for (const auto& item : functions) {
        if (!text.empty()) text.push_back('\n');
        const Json record =
            Json::array({item.file, item.line, item.end_line, item.anchor.value, item.name,
                         item.signature, item.signature_shape,
                         item.enclosing_type ? Json(*item.enclosing_type) : Json(nullptr)});
        text += lapilli::json::stringify(record);
    }
    try {
        return lapilli::crypto::sha256_hex(text);
    } catch (const lapilli::crypto::CryptoError& error) {
        return Unexpected(DiscoveryDiagnostic{DiscoveryError::DigestFailed, error.what()});
    }
}

std::optional<DiscoveryDiagnostic> incomplete_identity(const core::AnalysisContext& context) {
    std::size_t missing = 0;
    std::string sample;
    for (const auto& node : context.functions) {
        if (node.id && !node.signature_shape.value_or("").empty()) continue;
        if (++missing > 3) continue;
        if (!sample.empty()) sample += ", ";
        sample += repo_relative(context.repo_path, node.source_range.file_path) + ":" +
                  std::to_string(node.source_range.start.line + 1) + " " + node.name;
    }
    if (missing == 0) return std::nullopt;
    return DiscoveryDiagnostic{DiscoveryError::MissingIdentity,
                               "orphan investigation requires Anchor IDs and signature shapes for "
                               "every function; missing " +
                                   std::to_string(missing) + ": " + sample};
}

// Functions which no semantic domain implements, ordered by their analyzed path and position.
std::vector<FunctionNode> orphans(const core::AnalysisContext& context) {
    std::set<AnchorId> assigned;
    if (context.domains) {
        for (const auto& domain : semantic_detection_results(*context.domains))
            assigned.insert(domain.implementors.begin(), domain.implementors.end());
    }
    std::vector<std::pair<OrphanFunctionLocation, const FunctionNode*>> ordered;
    for (const auto& node : context.functions) {
        if (assigned.contains(node.id.value())) continue;
        ordered.emplace_back(locate(node, normalize_slashes(node.source_range.file_path)), &node);
    }
    std::ranges::stable_sort(
        ordered, [](const auto& a, const auto& b) { return location_less(a.first, b.first); });
    std::vector<FunctionNode> nodes;
    for (const auto& entry : ordered) nodes.push_back(*entry.second);
    return nodes;
}

bool group_less(const OrphanFeatureGroup& a, const OrphanFeatureGroup& b) {
    const auto compare = lapilli::text::js_compare;
    if (const int order = compare(a.label, b.label)) return order < 0;
    if (const int order = compare(a.kind, b.kind)) return order < 0;
    return compare(a.group_id, b.group_id) < 0;
}

Expected<std::vector<OrphanFeatureGroup>, DiscoveryDiagnostic> group_by_module(
    const modules::GraphModuleEvaluation& evaluated, const Locations& functions) {
    std::map<std::string, double> cohesion;
    for (const auto& item : evaluated.evaluation.cohesion) cohesion[item.module_id] = item.cohesion;
    std::map<AnchorId, const OrphanFunctionLocation*> by_anchor;
    for (const auto& item : functions) by_anchor[item.anchor] = &item;

    std::vector<OrphanFeatureGroup> groups;
    for (const auto& module : evaluated.modules) {
        Locations members;
        for (const auto& anchor : module.anchors) {
            const auto found = by_anchor.find(anchor);
            if (found != by_anchor.end()) members.push_back(*found->second);
        }
        if (members.empty()) continue;
        std::ranges::stable_sort(members, location_less);
        auto id = hash_evidence(members);
        if (!id) return Unexpected(id.error());
        const auto score = cohesion.find(module.id);
        groups.push_back(
            {.group_id = std::move(*id),
             .module_id = module.id,
             .kind = module.kind == modules::ModuleGranularity::Class ? "class" : "dir",
             .label = normalize_slashes(module.label),
             .size = members.size(),
             .function_count = members.size(),
             .cohesion = score == cohesion.end() ? 0 : score->second,
             .functions = std::move(members)});
    }
    std::ranges::stable_sort(groups, group_less);
    return groups;
}
} // namespace

std::string_view to_string(DiscoveryError code) noexcept {
    switch (code) {
        case DiscoveryError::InvalidMinimum: return "invalid minimum";
        case DiscoveryError::MissingIdentity: return "missing identity";
        case DiscoveryError::ModuleEvaluation: return "module evaluation";
        case DiscoveryError::DigestFailed: return "digest failed";
    }
    return "unknown discovery error";
}

Expected<OrphanInvestigation, DiscoveryDiagnostic> investigate_orphan_functions(
    const core::AnalysisContext& context, const OrphanInvestigationOptions& options) {
    OrphanInvestigation result{};
    result.min_group_functions = options.min_group_functions.value_or(3);
    result.granularity = options.granularity.value_or(modules::ModuleGranularity::Dir);
    if (!lapilli::js_math::js_is_integer(result.min_group_functions) ||
        result.min_group_functions < 1) {
        return Unexpected(DiscoveryDiagnostic{DiscoveryError::InvalidMinimum,
                                              "minGroupFunctions must be a positive integer"});
    }
    if (auto missing = incomplete_identity(context)) return Unexpected(std::move(*missing));
    const auto nodes = orphans(context);
    for (const auto& node : nodes) {
        result.functions.push_back(
            locate(node, repo_relative(context.repo_path, node.source_range.file_path)));
    }
    auto snapshot = hash_evidence(result.functions);
    if (!snapshot) return Unexpected(snapshot.error());
    result.snapshot_id = std::move(*snapshot);
    if (nodes.empty()) return result;

    const auto evaluated =
        modules::evaluate_modules_from_graph(context.graph, nodes, result.granularity);
    if (!evaluated) {
        return Unexpected(DiscoveryDiagnostic{DiscoveryError::ModuleEvaluation,
                                              std::string(modules::to_string(evaluated.error()))});
    }
    auto groups = group_by_module(*evaluated, result.functions);
    if (!groups) return Unexpected(groups.error());
    result.groups = std::move(*groups);
    std::set<AnchorId> proposed;
    for (const auto& group : result.groups) {
        if (static_cast<double>(group.size) < result.min_group_functions) continue;
        result.candidate_groups.push_back(group);
        for (const auto& item : group.functions) proposed.insert(item.anchor);
    }
    for (const auto& item : result.functions)
        if (!proposed.contains(item.anchor)) result.remaining_functions.push_back(item);
    return result;
}

} // namespace anatomia::domains::discovery
