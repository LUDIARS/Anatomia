// @spec 検索
// @spec caller / callee
#include "project/query.hpp"

namespace anatomia::project::detail {

std::optional<graph::SymbolLookupOptions::Mode> match_mode(std::string_view mode) {
    using Mode = graph::SymbolLookupOptions::Mode;
    if (mode == "exact") return Mode::Exact;
    if (mode == "prefix") return Mode::Prefix;
    if (mode == "substring") return Mode::Substring;
    return std::nullopt;
}

Expected<Hits, graph::GraphError> lookup(const core::AnalysisContext& context, Lookup operation,
                                         std::string_view symbol,
                                         graph::SymbolLookupOptions options) {
    const auto& functions = context.functions;
    const auto& graph = context.graph;
    if (operation == Lookup::Callers)
        return graph::callers_of(functions, graph, symbol, options.limit);
    if (operation == Lookup::Callees)
        return graph::callees_of(functions, graph, symbol, options.limit);
    const auto index = graph::build_symbol_index(functions);
    if (!index) return Unexpected{index.error()};
    return graph::find_symbol(*index, graph, symbol, options);
}

Json hits_json(const Hits& hits) {
    auto values = Json::array();
    for (const auto& hit : hits) {
        values.push_back({{"name", hit.name},
                          {"signature", hit.signature},
                          {"filePath", hit.file_path},
                          {"startLine", hit.start_line},
                          {"endLine", hit.end_line},
                          {"anchor", hit.anchor ? Json(hit.anchor->value) : Json(nullptr)},
                          {"fanIn", hit.fan_in},
                          {"fanOut", hit.fan_out}});
    }
    return Json{{"hits", std::move(values)}};
}

Json list_json(ProjectManager& manager) {
    auto values = Json::array();
    for (const auto& project : manager.list())
        values.push_back(RegistryOrder::encode(manager.registry(), project));
    const auto selected = manager.selected();
    return Json{{"projects", std::move(values)},
                {"selected", selected ? Json(*selected) : Json(nullptr)}};
}

Json spec_config_json(const SpecConfigStatus& status, Json object) {
    using Source = SpecConfigStatus::Source;
    switch (status.source) {
        case Source::Configured: object["source"] = "configured"; break;
        case Source::Root: object["source"] = "root"; break;
        case Source::Missing: object["source"] = "missing"; break;
        case Source::Auto: object["source"] = "auto"; break;
    }
    if (status.dirs) object["dirs"] = *status.dirs;
    return object;
}
} // namespace anatomia::project::detail
