#include "project/query_adapters.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <lorica/byte_view.hpp>
#include <lorica/checked_integer.hpp>

#include <cstdint>

namespace anatomia::mcp {
Expected<std::string_view, Error> detail::text(const Json& args, std::string_view key) {
    const auto it = args.find(key);
    if (it == args.end() || !it->is_string())
        return Unexpected{Error{std::string{key} + " must be a string"}};
    const auto& value = it->get_ref<const std::string&>();
    const auto bytes = std::as_bytes(std::span{value});
    // V8 bounds strings in UTF-16 units, with up to three UTF-8 bytes per unit.
    constexpr std::size_t kMaxUnits = 0x1fffffe8;
    if (!lorica::byte_view::make(bytes.data(), bytes.size(), 3 * kMaxUnits) ||
        lapilli::text::js_length(value) > kMaxUnits)
        return Unexpected{Error{std::string{key} + " exceeds the Node string limit"}};
    return std::string_view{value};
}

Expected<std::optional<std::string_view>, Error> detail::project_id(const Json& args) {
    if (!args.is_object()) return Unexpected{Error{"expected tool argument object"}};
    if (!args.contains("project")) return std::optional<std::string_view>{};
    const auto project = text(args, "project");
    if (!project) return Unexpected{project.error()};
    return std::optional{*project};
}

Result detail::with_analysis(const ToolContext& source, const Json& args,
                             const std::function<Result(const core::AnalysisContext&)>& run) {
    const auto project = project_id(args);
    if (!project) return Unexpected{project.error()};
    if (source.manager) {
        const auto ctx = source.manager->get_context(*project);
        if (!ctx) return Unexpected{Error{ctx.error().message}};
        return run(**ctx);
    }
    if (!source.analysis) return Unexpected{Error{"Missing analysis context"}};
    return run(*source.analysis);
}

Result detail::symbols(const ToolContext& source, const Json& args, Lookup operation) {
    const auto symbol = text(args, operation == Lookup::Find ? "name" : "symbol");
    if (!symbol) return Unexpected{symbol.error()};
    graph::SymbolLookupOptions options;
    if (operation == Lookup::Find && args.contains("mode")) {
        const auto value = text(args, "mode");
        if (!value) return Unexpected{value.error()};
        const auto mode = project::detail::match_mode(*value);
        if (!mode) return Unexpected{Error{"mode must be exact, prefix or substring"}};
        options.mode = *mode;
    }
    if (args.contains("limit")) {
        const auto& value = args.at("limit");
        const double number = value.is_number() ? value.get<double>() : 0;
        if (!lapilli::js_math::js_is_safe_integer(number) || number <= 0)
            return Unexpected{Error{"limit must be a positive integer"}};
        const auto limit = lorica::narrow<std::ptrdiff_t>(static_cast<std::int64_t>(number));
        if (!limit) return Unexpected{Error{"limit out of range"}};
        options.limit = *limit;
    }
    return with_analysis(source, args, [&](const core::AnalysisContext& ctx) -> Result {
        const auto result = project::detail::lookup(ctx, operation, *symbol, options);
        if (!result) return Unexpected{Error{std::string{graph::to_string(result.error())}}};
        return project::detail::hits_json(*result);
    });
}

Result tool_find(const ToolContext& source, const Json& args) {
    return detail::symbols(source, args, detail::Lookup::Find);
}
} // namespace anatomia::mcp
