#include "entrypoints/config.hpp"

#include "common/js/json_diagnostic.hpp"
#include "entrypoints/names.hpp"
#include "frameworks/scan_text.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>

#include <algorithm>
#include <set>

namespace anatomia::entrypoints {
namespace scan = frameworks::scan;
namespace {
template <class T>
using Parsed = Expected<T, EntryPointFailure>;

Unexpected<EntryPointFailure> invalid(std::string message) {
    return Unexpected{EntryPointFailure{EntryPointError::Config, std::move(message)}};
}

std::optional<std::string> unknown_keys(const Json& data,
                                        std::initializer_list<std::string_view> valid,
                                        const std::string& where) {
    std::vector<std::string> keys;
    for (auto it = data.begin(); it != data.end(); ++it) {
        if (std::ranges::find(valid, it.key()) == valid.end()) keys.push_back(it.key());
    }
    if (keys.empty()) return std::nullopt;
    std::ranges::sort(keys, lapilli::text::JsLess{});
    return where + " has unknown field(s): " + lapilli::text::js_join(keys, ", ");
}

Parsed<EntryPointRule> read_rule(const Json& raw, const std::string& where) {
    if (!raw.is_object()) return invalid(where + " must be objects");
    const auto unknown = unknown_keys(raw, {"symbol", "pathGlob", "namePattern", "class"}, where);
    if (unknown) return invalid(*unknown);
    EntryPointRule rule;
    for (const auto* key : {"symbol", "pathGlob", "namePattern"}) {
        if (!raw.contains(key)) continue;
        const auto& value = raw.at(key);
        if (!value.is_string() || value == "")
            return invalid(where + "." + key + " must be a non-empty string");
        auto text = value.get<std::string>();
        if (std::string_view(key) == "symbol")
            rule.symbol = std::move(text);
        else if (std::string_view(key) == "pathGlob")
            rule.path_glob = std::move(text);
        else
            rule.name_pattern = std::move(text);
    }
    if (raw.contains("class")) {
        const auto& value = raw.at("class");
        if (value.is_string())
            rule.entry_class = detail::class_for(value.get_ref<const std::string&>());
        if (!rule.entry_class) return invalid(where + ".class is not an entry class");
    }
    if (rule.name_pattern) {
        auto compiled = js::Regex::compile(*rule.name_pattern);
        if (!compiled) return invalid(compiled.error().message);
    }
    if (!rule.symbol && !rule.name_pattern && !rule.path_glob)
        return invalid(where + " needs symbol, pathGlob or namePattern");
    return rule;
}

std::string key_for(const EntryPointRule& rule) {
    auto key = rule.symbol.value_or("") + '\0' + rule.path_glob.value_or("") + '\0' +
               rule.name_pattern.value_or("") + '\0';
    if (rule.entry_class) key += detail::class_name(*rule.entry_class);
    return key;
}

Parsed<std::vector<EntryPointRule>> rules_for(const Json& config, const std::string& name) {
    std::vector<EntryPointRule> out;
    if (!config.contains(name)) return out;
    const auto& raw = config.at(name);
    if (!raw.is_array()) return invalid(name + " must be an array");
    for (const auto& item : raw) {
        auto next = read_rule(item, name + "[" + std::to_string(out.size()) + "]");
        if (!next) return Unexpected{next.error()};
        out.push_back(std::move(*next));
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return scan::compare(key_for(a), key_for(b)) < 0;
    });
    return out;
}

Parsed<EntryPointTraversal> traversal(const Json& raw) {
    if (!raw.is_object()) return invalid("traversal must be an object");
    const auto unknown = unknown_keys(raw, {"edgeKinds", "maxDepth"}, "traversal");
    if (unknown) return invalid(*unknown);
    EntryPointTraversal out;
    if (raw.contains("edgeKinds")) {
        const auto& kinds = raw.at("edgeKinds");
        constexpr auto kMessage = "traversal.edgeKinds must be a non-empty list of edge kinds";
        if (!kinds.is_array() || kinds.empty()) return invalid(kMessage);
        std::set<std::string> unique;
        for (const auto& kind : kinds) {
            if (!kind.is_string()) return invalid(kMessage);
            unique.insert(kind.get<std::string>());
        }
        out.edge_kinds.clear();
        for (const auto& kind : unique) {
            const auto it = std::ranges::find(detail::kEdges, kind);
            if (it == detail::kEdges.end()) return invalid(kMessage);
            out.edge_kinds.push_back(static_cast<EdgeKind>(it - detail::kEdges.begin()));
        }
    }
    if (raw.contains("maxDepth")) {
        const auto depth = lapilli::json::js_number_value(raw.at("maxDepth"));
        if (!lapilli::js_math::js_is_integer(depth) || depth < 1)
            return invalid("traversal.maxDepth must be a positive integer");
        out.max_depth = depth;
    }
    return out;
}

std::string glob_expression(std::string_view glob) {
    constexpr std::string_view kMeta = R"(.+^${}()|[]\)";
    std::string out = "^";
    for (std::size_t i = 0; i < glob.size(); ++i) {
        const auto c = glob.at(i);
        if (c == '*' && i + 1 < glob.size() && glob.at(i + 1) == '*') {
            ++i;
            out += ".*";
        } else if (c == '*')
            out += "[^/]*";
        else if (c == '\0')
            out += ".*";
        else {
            if (kMeta.contains(c)) out += '\\';
            out += c;
        }
    }
    return out + "$";
}
lapilli::fs::ReadResult config_bytes(std::string_view repo) {
    const auto file = lapilli::fs::from_utf8(repo) / ".anatomia" / "entrypoints.json";
    return lapilli::fs::read_file(file, lapilli::json::JsonLimits{}.max_bytes);
}
std::string error_code(const lapilli::fs::ReadResult& input) {
    if (input.status == lapilli::fs::ReadStatus::missing) return "ENOENT";
    if (input.error.ends_with("is a directory")) return "EISDIR";
    if (input.status == lapilli::fs::ReadStatus::too_large) return "EFBIG";
    return input.error.starts_with("cannot open") ? "EACCES" : "unknown-error";
}
} // namespace

EntryPointConfig default_entry_point_config() { return {}; }
bool is_test_path(std::string_view rel_path) {
    return scan::Matcher{}.test(rel_path,
                                R"((?:^|\/)(?:__tests__|tests)\/|\.(?:test|spec)\.[cm]?[jt]sx?$)");
}
Parsed<EntryPointConfig> normalize_entry_point_config(const Json& raw) noexcept {
    try {
        if (!raw.is_object()) return invalid("entrypoints config must be an object");
        const auto unknown = unknown_keys(raw, {"includeTests", "include", "exclude", "traversal"},
                                          "entrypoints config");
        if (unknown) return invalid(*unknown);
        if (raw.contains("includeTests") && !raw.at("includeTests").is_boolean())
            return invalid("includeTests must be a boolean");
        auto include = rules_for(raw, "include");
        if (!include) return Unexpected{include.error()};
        auto exclude = rules_for(raw, "exclude");
        if (!exclude) return Unexpected{exclude.error()};
        EntryPointConfig config{.include_tests = raw.value("includeTests", false),
                                .include = std::move(*include),
                                .exclude = std::move(*exclude),
                                .traversal = {}};
        if (raw.contains("traversal")) {
            auto parsed = traversal(raw.at("traversal"));
            if (!parsed) return Unexpected{parsed.error()};
            config.traversal = std::move(*parsed);
        }
        return config;
    } catch (...) {
        return invalid("invalid entrypoints config");
    }
}

Parsed<std::string> compute_entry_point_config_revision(std::string_view repo_path) noexcept {
    try {
        auto read = config_bytes(repo_path);
        if (read.status != lapilli::fs::ReadStatus::ok) {
            const auto code = error_code(read);
            read.bytes = code == "ENOENT" ? "<missing>" : "<unreadable:" + code + ">";
        }
        return "sha256:" + lapilli::crypto::sha256_hex(read.bytes);
    } catch (...) {
        return Unexpected{EntryPointFailure{EntryPointError::Digest, "entrypoints revision"}};
    }
}

Parsed<LoadedEntryPointConfig> load_entry_point_config(std::string_view repo_path) noexcept {
    try {
        const auto read = config_bytes(repo_path);
        LoadedEntryPointConfig out;
        if (read.status == lapilli::fs::ReadStatus::missing) return out;
        std::string message;
        if (read.status != lapilli::fs::ReadStatus::ok)
            message = ".anatomia/entrypoints.json unreadable (" + error_code(read) + ")";
        else {
            std::string why;
            const auto text = lapilli::text::sanitize_utf8(read.bytes);
            const auto data = lapilli::json::try_parse(text, {}, &why);
            if (data) {
                auto config = normalize_entry_point_config(*data);
                if (config)
                    return LoadedEntryPointConfig{.config = std::move(*config), .diagnostics = {}};
                why = config.error().message;
            } else
                why = js::json_syntax_error(text, why);
            message = "invalid .anatomia/entrypoints.json: " + why;
        }
        out.diagnostics.push_back(
            {EntryPointDiagnosticKind::ConfigInvalid, std::move(message), {}});
        return out;
    } catch (...) {
        return invalid("entrypoint config read failed");
    }
}

Parsed<bool> rule_matches(const EntryPointRule& rule, const EntryPointSymbol& symbol) {
    if (rule.symbol && *rule.symbol != symbol.anchor.value) {
        const auto parts = lapilli::text::split(*rule.symbol, '#');
        if (parts.size() < 2 || parts.front() != symbol.path || parts.at(1) != symbol.name)
            return false;
    }
    scan::Matcher matcher;
    const auto match =
        (!rule.path_glob || matcher.test(symbol.path, glob_expression(*rule.path_glob))) &&
        (!rule.name_pattern || matcher.test(symbol.name, *rule.name_pattern));
    if (matcher.error)
        return Unexpected{EntryPointFailure{EntryPointError::Pattern, matcher.error->message}};
    return match;
}
} // namespace anatomia::entrypoints
