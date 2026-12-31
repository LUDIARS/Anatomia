#include "entrypoints/definition.hpp"

#include "entrypoints/names.hpp"

#include <lapilli/crypto.hpp>

#include <cmath>

namespace anatomia::entrypoints {
namespace {
Json rules_json(const std::vector<EntryPointRule>& rules) {
    auto array = Json::array();
    for (const auto& rule : rules) {
        auto item = Json::object();
        if (rule.entry_class) item["class"] = detail::class_name(*rule.entry_class);
        if (rule.name_pattern) item["namePattern"] = *rule.name_pattern;
        if (rule.path_glob) item["pathGlob"] = *rule.path_glob;
        if (rule.symbol) item["symbol"] = *rule.symbol;
        array.push_back(std::move(item));
    }
    return array;
}
Json entry_json(const EntryPoint& entry) {
    auto classes = Json::array(), detectors = Json::array();
    for (const auto c : entry.classes) classes.push_back(detail::class_name(c));
    for (const auto d : entry.detector)
        detectors.push_back(detail::kDetectors.at(static_cast<std::size_t>(d)));
    Json item = {{"classes", classes}, {"detector", detectors}, {"id", entry.id}};
    if (entry.phase) item["phase"] = *entry.phase;
    item["reasons"] = entry.reasons;
    const auto& symbol = entry.symbol;
    item["symbol"] = {{"anchor", symbol.anchor.value},
                      {"line", symbol.line},
                      {"name", symbol.name},
                      {"path", symbol.path}};
    return item;
}
} // namespace

Expected<std::string, EntryPointFailure> detail::definition_fingerprint(
    const EntryPointManifest& manifest) {
    const auto& config = manifest.config;
    const auto depth = config.traversal.max_depth;
    if (!std::isfinite(depth))
        return Unexpected{EntryPointFailure{EntryPointError::Digest,
                                            "canonical JSON rejects non-finite numbers"}};
    try {
        auto kinds = Json::array();
        for (auto kind : config.traversal.edge_kinds)
            kinds.push_back(kEdges.at(static_cast<std::size_t>(kind)));
        const Json effective = {{"exclude", rules_json(config.exclude)},
                                {"include", rules_json(config.include)},
                                {"includeTests", config.include_tests},
                                {"traversal", {{"edgeKinds", kinds}, {"maxDepth", depth}}}};
        auto entries = Json::array();
        for (const auto& entry : manifest.entries) entries.push_back(entry_json(entry));
        const Json data = {{"config", effective}, {"entries", entries}};
        return "sha256:" + lapilli::crypto::sha256_hex(lapilli::json::stringify(data));
    } catch (...) {
        return Unexpected{
            EntryPointFailure{EntryPointError::Digest, "entry definition fingerprint"}};
    }
}
} // namespace anatomia::entrypoints
