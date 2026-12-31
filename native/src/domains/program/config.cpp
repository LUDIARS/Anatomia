#include "domains/program/config.hpp"

#include "common/js/json_diagnostic.hpp"
#include "common/types.hpp"
#include "domains/program/layer_policy.hpp"
#include "domains/program/support.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace anatomia::domains {
std::string_view to_string(ProgramDomainError error) noexcept {
    constexpr auto kNames =
        std::to_array<std::string_view>({"InvalidDeclaration", "InvalidGlob", "Io", "Digest"});
    const auto index = static_cast<std::size_t>(error);
    return index < kNames.size() ? kNames[index] : "Unknown";
}
namespace {
using Names = std::vector<std::string>;
Names read_names(const Json& row, const std::string& key) {
    if (!row.is_array() ||
        !std::ranges::all_of(row, [](const auto& v) { return v.is_string() && v != ""; }))
        throw std::invalid_argument(key + " must be an array of layer names");
    return row.get<Names>();
}
// Node reads a property of null as an error of its own, before any check of the declaration.
void require_not_null(const Json& value, const std::string& key) {
    if (value.is_null())
        throw std::invalid_argument("Cannot read properties of null (reading '" + key + "')");
}
Json parse_declaration(const std::string& text) {
    // JSON.parse refuses a byte order mark, and the parser below skips it.
    if (text.starts_with("\xEF\xBB\xBF"))
        throw std::invalid_argument(js::json_syntax_error(text, "invalid JSON"));
    try {
        return lapilli::json::parse(text);
    } catch (const lapilli::json::JsonError& error) {
        if (error.kind() != lapilli::json::JsonErrorKind::invalid) throw;
        throw std::invalid_argument(js::json_syntax_error(text, error.what()));
    }
}
ProgramDomainConfig read_config(const Json& value) {
    ProgramDomainConfig config;
    constexpr auto kInvalidLayer = "layers must be path-glob/layer declarations";
    require_not_null(value, "layers");
    if (!value.contains("layers") || !value.at("layers").is_array())
        throw std::invalid_argument(kInvalidLayer);
    for (const auto& item : value.at("layers")) {
        require_not_null(item, "glob");
        if (!item.contains("glob") || !item.at("glob").is_string() || !item.contains("layer") ||
            !item.at("layer").is_string())
            throw std::invalid_argument(kInvalidLayer);
        config.layers.push_back({item.at("glob").get<std::string>(),
                                 item.at("layer").get<std::string>(),
                                 std::make_shared<const Json>(item)});
    }
    if (!value.contains("mergeCouplingThreshold") ||
        !value.at("mergeCouplingThreshold").is_number() ||
        !std::isfinite(value.at("mergeCouplingThreshold").get<double>()) ||
        value.at("mergeCouplingThreshold") < 0)
        throw std::invalid_argument("mergeCouplingThreshold must be a non-negative number");
    config.merge_coupling_threshold = value.at("mergeCouplingThreshold").get<double>();
    if (value.contains("order")) config.order = read_names(value.at("order"), "order");
    if (value.contains("allow")) {
        const auto& allow = value.at("allow");
        if (!allow.is_object())
            throw std::invalid_argument(
                "allow must be an object mapping a layer to the layers it may depend on");
        Names keys;
        for (const auto& item : allow.items()) keys.push_back(item.key());
        std::ranges::sort(keys, lapilli::text::JsLess{});
        config.allow.emplace();
        for (const auto& key : keys)
            config.allow->set(key, read_names(allow.at(key), "allow[\"" + key + "\"]"));
    }
    const auto valid = validate_layer_declaration(config, config.layers);
    if (!valid) throw std::invalid_argument(valid.error().message);
    // Keep the declared order: the first matching glob wins, so a repository can list one file
    // before the directory glob that also covers it.
    return config;
}
} // namespace
ProgramDomainResult<LoadedProgramDomainConfig> load_program_domain_config_with_presence(
    std::string_view repo) noexcept {
    try {
        const auto path = lapilli::fs::from_utf8(repo) / ".anatomia/layers.json";
        std::error_code ec;
        const auto status = std::filesystem::status(path, ec);
        if (ec == std::errc::no_such_file_or_directory || (!ec && !std::filesystem::exists(status)))
            return LoadedProgramDomainConfig{};
        if (ec)
            return program::failure("invalid .anatomia/layers.json: " + ec.message(),
                                    ProgramDomainError::Io);
        const auto text =
            lapilli::text::sanitize_utf8(lapilli::fs::read_file_or_throw(path, 0x7fffffff));
        return LoadedProgramDomainConfig{.config = read_config(parse_declaration(text)),
                                         .present = true};
    } catch (const std::exception& ex) {
        return program::failure("invalid .anatomia/layers.json: " + std::string{ex.what()});
    }
}
ProgramDomainResult<ProgramDomainConfig> load_program_domain_config(
    std::string_view repo) noexcept {
    auto loaded = load_program_domain_config_with_presence(repo);
    if (!loaded) return Unexpected{loaded.error()};
    return std::move(loaded->config);
}
} // namespace anatomia::domains
