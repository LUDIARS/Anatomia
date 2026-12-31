#include "entrypoints/detect.hpp"

#include "core/analyze.hpp"
#include "entrypoints/config.hpp"
#include "entrypoints/detectors/index.hpp"
#include "entrypoints/names.hpp"
#include "frameworks/scan_text.hpp"
#include "screens/detect.hpp"

#include <lapilli/fs.hpp>

#include <algorithm>
#include <set>

namespace anatomia::entrypoints {
namespace scan = frameworks::scan;
namespace {
using Fields = PackageManifest::Fields;

Fields read_fields(const Json& obj) {
    Fields fields;
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (it->is_string()) fields.set(it.key(), it->get<std::string>());
    }
    return fields;
}

std::optional<PackageManifest> read_manifest(const std::string& repo) {
    const auto path = lapilli::fs::from_utf8(repo) / "package.json";
    const auto file = lapilli::fs::read_file(path, lapilli::json::JsonLimits{}.max_bytes);
    if (file.status != lapilli::fs::ReadStatus::ok) return std::nullopt;
    auto value = lapilli::json::try_parse(lapilli::text::sanitize_utf8(file.bytes));
    if (!value || !value->is_object()) return std::nullopt;
    PackageManifest manifest;
    if ((*value)["main"].is_string()) manifest.main = (*value)["main"].get<std::string>();
    if ((*value)["bin"].is_string()) manifest.bin = (*value)["bin"].get<std::string>();
    if ((*value)["bin"].is_object()) manifest.bin = read_fields((*value)["bin"]);
    if ((*value)["scripts"].is_object()) manifest.scripts = read_fields((*value)["scripts"]);
    return manifest;
}

Fields read_sources(const core::AnalysisContext& ctx) {
    std::vector<std::pair<std::string, std::string>> files;
    for (const auto& file : ctx.files) {
        const auto read = lapilli::fs::read_file(lapilli::fs::from_utf8(file.path),
                                                 lapilli::json::JsonLimits{}.max_bytes);
        files.emplace_back(scan::relative(ctx.repo_path, file.path),
                           lapilli::text::sanitize_utf8(read.bytes));
    }
    std::stable_sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
        return scan::compare(a.first, b.first) < 0;
    });
    Fields sources;
    for (auto& [path, text] : files) sources.set(path, std::move(text));
    return sources;
}
template <class T>
void unique_sort(std::vector<T>& values, const auto& key) {
    std::ranges::sort(values, lapilli::text::JsLess{}, key);
    values.erase(std::ranges::unique(values).begin(), values.end());
}
} // namespace

std::string_view to_string(EntryPointError error) noexcept {
    switch (error) {
        case EntryPointError::Config: return "config";
        case EntryPointError::Pattern: return "pattern";
        case EntryPointError::Source: return "source";
        case EntryPointError::Graph: return "graph";
        case EntryPointError::Digest: return "digest";
    }
    return "entrypoints";
}

std::vector<EntryPoint> fold_seeds(std::span<const EntryPointSeed> seeds,
                                   const SymbolIndex& index) {
    lapilli::OrderedMap<std::string, EntryPoint> grouped;
    for (const auto& seed : seeds) {
        const auto& id = seed.anchor.value;
        const auto* symbol = index.get(id);
        if (!symbol) continue;
        if (!grouped.has(id)) grouped.set(id, EntryPoint{id, {}, {}, *symbol, {}, {}});
        auto* entry = grouped.get(id);
        entry->classes.push_back(seed.entry_class);
        entry->detector.push_back(seed.detector);
        entry->reasons.push_back(seed.reason);
        if (seed.phase && !seed.phase->empty() &&
            (!entry->phase || lapilli::text::js_compare(*seed.phase, *entry->phase) < 0))
            entry->phase = seed.phase;
    }
    std::vector<EntryPoint> out;
    for (auto& [anchor, entry] : grouped) {
        unique_sort(entry.classes, detail::class_name);
        unique_sort(entry.detector, [](auto kind) {
            return detail::kDetectors.at(static_cast<std::size_t>(kind));
        });
        unique_sort(entry.reasons, std::identity{});
        out.push_back(std::move(entry));
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const auto& a, const auto& b) { return scan::compare(a.id, b.id) < 0; });
    return out;
}

Expected<EntryPointManifest, EntryPointFailure> build_entry_point_manifest(
    const DetectorInput& input, std::span<const EntryPointDiagnostic> prior_diagnostics) {
    EntryPointManifest manifest{
        {}, {prior_diagnostics.begin(), prior_diagnostics.end()}, input.config};
    std::vector<EntryPointSeed> seeds;
    for (auto detector : detectors) {
        auto matches = detector(input);
        if (!matches) return Unexpected{matches.error()};
        seeds.insert(seeds.end(), matches->begin(), matches->end());
    }
    for (auto& entry : fold_seeds(seeds, input.symbols)) {
        bool excluded = false;
        for (const auto& rule : input.config.exclude) {
            auto match = rule_matches(rule, entry.symbol);
            if (!match) return Unexpected{match.error()};
            if (*match) {
                excluded = true;
                break;
            }
        }
        if (!excluded) manifest.entries.push_back(std::move(entry));
    }
    auto& issues = manifest.diagnostics;
    if (manifest.entries.empty())
        issues.push_back({EntryPointDiagnosticKind::NoEntryDetected,
                          "no entry point detected (conventions and config both empty)",
                          {}});
    std::stable_sort(issues.begin(), issues.end(), [](const auto& a, const auto& b) {
        const auto name = [](const auto& item) {
            return detail::kDiagnostics.at(static_cast<std::size_t>(item.kind));
        };
        const auto order = scan::compare(name(a), name(b));
        return order != 0 ? order < 0 : scan::compare(a.message, b.message) < 0;
    });
    return manifest;
}

Expected<EntryPointManifest, EntryPointFailure> detect_entry_points(
    const core::AnalysisContext& ctx, const DetectEntryPointsOptions& options) {
    LoadedEntryPointConfig loaded;
    if (!options.config) {
        auto result = load_entry_point_config(ctx.repo_path);
        if (!result) return Unexpected{result.error()};
        loaded = std::move(*result);
    }
    const auto& config = options.config ? *options.config : loaded.config;
    const auto package = read_manifest(ctx.repo_path);
    const SymbolIndex index(ctx.repo_path, ctx.functions);
    const auto sources = read_sources(ctx);
    screens::ScreenGraph detected;
    if (!options.screens) {
        auto graph = screens::detect_screens(ctx);
        if (!graph)
            return Unexpected{EntryPointFailure{EntryPointError::Source,
                                                std::string(screens::to_string(graph.error()))}};
        detected = std::move(*graph);
    }
    const DetectorInput input{ctx.repo_path,
                              config,
                              index,
                              sources,
                              ctx.files,
                              options.screens ? *options.screens : detected,
                              ctx.project_profile ? &*ctx.project_profile : nullptr,
                              package ? &*package : nullptr};
    return build_entry_point_manifest(input, loaded.diagnostics);
}
} // namespace anatomia::entrypoints
