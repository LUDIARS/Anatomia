// @spec オントロジー（プラグイン式）
#include "domains/core/ontology.hpp"

#include "common/environment.hpp"
#include "common/js/object.hpp"
#include "domains/core/assignment.hpp"
#include "domains/core/parameters.hpp"
#include "domains/core/paths.hpp"

#include <lapilli/fs.hpp>

#include <array>
#include <filesystem>
#include <iostream>
namespace anatomia::domains {
namespace {
using parameters::optional_value;
namespace fs = std::filesystem;
namespace host = paths::host;
using lapilli::fs::from_utf8;
using lapilli::fs::to_utf8;
using Strings = std::vector<std::string>;
using Definitions = std::vector<DomainDef>;
using lapilli::text::js_trim;
std::string escape_warning(std::string_view value) {
    constexpr std::string_view kDigits = "0123456789abcdef";
    std::string output;
    for (char ch : value) {
        const auto byte = static_cast<unsigned char>(ch);
        if (byte < 32 || byte == 127) {
            output += "\\u00";
            output += kDigits[byte / 16];
            output += kDigits[byte % 16];
        } else
            output += ch;
    }
    return output;
}
void report_skip(const LoadOntologyOptions& options, const std::string& file,
                 const std::string& reason) {
    const OntologySkip entry{file, reason};
    if (options.on_skip)
        options.on_skip(entry);
    else
        warn_ontology_skip(entry);
}
NodeFilter parse_membership(const Json& value) {
    NodeFilter rule;
    if (auto kind = optional_value<std::string>(value, "kind")) {
        constexpr std::array<std::string_view, 5> kKinds{"function", "method", "class", "module",
                                                         "file"};
        const auto iter = std::ranges::find(kKinds, *kind);
        rule.kind = static_cast<NodeKind>(iter - kKinds.begin());
    }
    rule.name_pattern = optional_value<std::string>(value, "namePattern");
    rule.path_pattern = optional_value<std::string>(value, "pathPattern");
    rule.signature_shape_pattern = optional_value<std::string>(value, "signatureShapePattern");
    rule.tags = optional_value<Strings>(value, "tags");
    return rule;
}
TemplateRule parse_template(const Json& value) {
    constexpr std::array<std::string_view, 4> kLanguages{"cpp", "c_sharp", "typescript", "tsx"};
    const auto lang = std::ranges::find(kLanguages, value.at("language").get<std::string>());
    if (lang == kLanguages.end())
        throw DomainDiagnostic{DomainError::InvalidTemplate, "unsupported template language"};
    return {value.at("id").get<std::string>(),  value.at("pattern").get<std::string>(),
            value.value("metavars", Strings{}), static_cast<Lang>(lang - kLanguages.begin()),
            value.value("positive", false),     optional_value<std::string>(value, "description")};
}
void add_filters(DomainDef& result, const Json& value) {
    if (value.contains("membership")) {
        result.membership.emplace();
        for (const auto& item : value.at("membership"))
            result.membership->push_back(parse_membership(item));
    }
}
// Validate a complete definition and preserve its original member order for hashing.
DomainDef parse_definition(const Json& value, const std::string& file) {
    const DomainDiagnostic malformed{DomainError::InvalidDefinition,
                                     "invalid DomainDef in " + file};
    try {
        if (!value.at("presetRules").is_array() || !value.at("templateRules").is_array() ||
            (value.contains("membership") && !value.at("membership").is_array()))
            throw malformed;
        DomainDef result;
        result.name = value.at("name").get<std::string>();
        result.description = value.at("description").get<std::string>();
        if (const auto role = optional_value<std::string>(value, "role")) {
            if (*role != "semantic" && *role != "policy") throw malformed;
            result.role = *role == "policy" ? DomainRole::Policy : DomainRole::Semantic;
        }
        const auto valid = assert_domain_definition_name(result.name);
        if (!valid) throw valid.error();
        for (const auto& config : value.at("presetRules"))
            result.preset_rules.push_back(
                {config.at("preset").get<std::string>(), config.value("params", Json::object())});
        for (const auto& rule : value.at("templateRules"))
            result.template_rules.push_back(parse_template(rule));
        add_filters(result, value);
        result.card_template = optional_value<std::string>(value, "cardTemplate");
        result.source_definition = value;
        return result;
    } catch (const Json::exception&) {
        throw malformed;
    }
}
// Read builtins only from regular files. Missing configuration uses the project default.
BuiltinSelection selection_file(const std::string& file) {
    const auto path = from_utf8(file);
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    if (ec == std::errc::no_such_file_or_directory) return kDefaultBuiltinSelection;
    if (ec)
        throw DomainDiagnostic{DomainError::InvalidBuiltinSelection,
                               "unable to inspect builtins.json"};
    if (!fs::is_regular_file(status))
        throw DomainDiagnostic{DomainError::InvalidBuiltinSelection,
                               "builtins.json must be a regular file"};
    const auto data = lapilli::fs::read_file(path, 0x1fffffe8);
    if (data.status == lapilli::fs::ReadStatus::missing) return kDefaultBuiltinSelection;
    if (data.status != lapilli::fs::ReadStatus::ok)
        throw DomainDiagnostic{DomainError::InvalidBuiltinSelection,
                               "unable to read builtins.json"};
    auto doc = lapilli::json::try_parse(data.bytes);
    if (!doc)
        throw DomainDiagnostic{DomainError::InvalidBuiltinSelection,
                               "invalid JSON in builtins.json"};
    if (doc->contains("enabled")) {
        const auto& enabled = doc->at("enabled");
        if (enabled == "all") return BuiltinMode::All;
        if (enabled == "none") return BuiltinMode::None;
        if (enabled.is_array() &&
            std::ranges::all_of(enabled, [](const Json& item) { return item.is_string(); }))
            return enabled.get<Strings>();
    }
    throw DomainDiagnostic{
        DomainError::InvalidBuiltinSelection,
        R"(invalid builtins.json: "enabled" must be "all", "none", or a string[])"};
}
// Handle the two special modes before splitting the comma-separated allowlist.
std::optional<BuiltinSelection> read_environment() {
    if (const auto env = anatomia::read_environment_variable("ANATOMIA_BUILTIN_DOMAINS")) {
        const auto input = js_trim(*env);
        if (input == "all") return BuiltinMode::All;
        if (input == "none") return BuiltinMode::None;
        if (!input.empty()) {
            Strings names;
            for (const auto& item : lapilli::text::js_split(input, ",")) {
                const auto name = js_trim(item);
                if (!name.empty()) names.push_back(name);
            }
            return names;
        }
    }
    return {};
}
BuiltinSelection select_builtins(const std::string& dir, const LoadOntologyOptions& options) {
    if (options.builtins) return *options.builtins;
    const auto env = read_environment();
    if (env) return *env;
    if (dir.empty()) return kDefaultBuiltinSelection;
    const auto file = host::join(dir, kBuiltinSelectionFile);
    try {
        return selection_file(file);
    } catch (const DomainDiagnostic& error) {
        if (!options.skip_invalid) throw;
        report_skip(options, file, error.message);
        return kDefaultBuiltinSelection;
    }
}
// Decode an array into a temporary batch so no partial file enters the ontology.
Definitions read_definitions(const std::string& file) {
    const auto path = from_utf8(file);
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    if (ec)
        throw DomainDiagnostic{DomainError::ReadFailed, "unable to inspect ontology definition"};
    if (!fs::is_regular_file(status))
        throw DomainDiagnostic{DomainError::InvalidDefinition,
                               "ontology definitions must be regular files"};
    const auto data = lapilli::fs::read_file(path, 0x1fffffe8);
    if (data.status != lapilli::fs::ReadStatus::ok)
        throw DomainDiagnostic{DomainError::ReadFailed, data.error};
    auto parsed = lapilli::json::try_parse(lapilli::text::sanitize_utf8(data.bytes));
    if (!parsed)
        throw DomainDiagnostic{DomainError::InvalidDefinition, "invalid ontology definition JSON"};
    js::order_keys(*parsed);
    Definitions result;
    if (parsed->is_array())
        for (const auto& item : *parsed) result.push_back(parse_definition(item, file));
    else
        result.push_back(parse_definition(*parsed, file));
    return result;
}
void insert_definitions(DomainOntology& result, const std::string& file,
                        const LoadOntologyOptions& options) {
    try {
        for (const auto& def : read_definitions(file)) result.domains.set(def.name, def);
    } catch (const DomainDiagnostic& error) {
        if (!options.skip_invalid) throw;
        report_skip(options, file, error.message);
    }
}
// Process files in directory name order. Executable extensions are never read.
void load_dir(DomainOntology& result, const std::string& dir, const LoadOntologyOptions& options) {
    Strings files;
    try {
        for (const auto& entry : fs::directory_iterator(from_utf8(dir)))
            files.push_back(to_utf8(entry.path().filename()));
    } catch (const fs::filesystem_error&) {
        throw DomainDiagnostic{DomainError::ReadFailed, "unable to read ontology directory"};
    }
    std::ranges::sort(files);
    for (const auto& name : files) {
        if (name == kBuiltinSelectionFile) continue;
        const auto ext = paths::lower_case(host::extname(name));
        const auto file = host::join(dir, name);
        if (ext == ".js" || ext == ".mjs") {
            report_skip(options, file,
                        "JavaScript ontology definitions are disabled; use declarative JSON");
            continue;
        }
        if (ext != ".json") continue;
        insert_definitions(result, file, options);
    }
}
// Keep the path library's diagnostic while reporting an ontology read failure.
DomainDiagnostic plugin_path_diagnostic(node_path::PathError cause) {
    return {DomainError::ReadFailed, std::string(node_path::to_string(cause))};
}
// Resolve only the plugin search root here. Each root still has its own builtin selection.
std::string resolve_plugin_dir(std::optional<std::string_view> requested) {
    std::optional<std::string> env;
    if (!requested || requested->empty()) {
        env = anatomia::read_environment_variable("ANATOMIA_PLUGIN_DIR");
        if (!env || env->empty()) return {};
        requested = *env;
    }
    auto resolved = host::resolve(*requested);
    if (!resolved) throw plugin_path_diagnostic(resolved.error());
    return std::move(*resolved);
}
} // namespace
const std::vector<DomainDef> builtin_domains{
    {"transition-guard-example",
     "State held behind transition functions; state mutation only via *Transition/*Apply; no "
     "forbidden direct mutation.",
     DomainRole::Policy,
     {{"noCycle", Json{{"scopePattern", "Transition$"}}}},
     {{"no-direct-mutate",
       "$SKILL.mutate($STATE)",
       {"SKILL", "STATE"},
       Lang::Cpp,
       false,
       "Forbid direct state mutation via .mutate(); go through a transition."}},
     {},
     "Summarise this state machine: its states, the transition functions, and how mutation is "
     "gated.",
     {}},
    {"hot-path-processor",
     "Per-frame hot functions (tagged `hotPath`): no allocation in the hot path.",
     DomainRole::Policy,
     {{"hotPathNoAlloc", Json{{"hotPathTag", "hotPath"}, {"allocTag", "alloc"}}}},
     {},
     {},
     "Summarise this hot-path processor: the per-frame entry points, what they touch, and any "
     "allocation risk.",
     {}}};
void warn_ontology_skip(const OntologySkip& skip) {
    std::cerr << "[anatomia] ontology definition skipped: " << escape_warning(skip.file) << ": "
              << escape_warning(skip.reason) << '\n';
}
namespace {
// realpathSync() walks down the absolute path and names the first part which is missing.
fs::path real_repo_path(std::string_view repo_path) {
    std::error_code code;
    auto real = fs::canonical(from_utf8(repo_path), code);
    if (!code) return real;
    fs::path part;
    for (const auto& name : fs::absolute(from_utf8(repo_path)).lexically_normal()) {
        part /= name;
        if (!fs::exists(fs::symlink_status(part, code)) &&
            code == std::errc::no_such_file_or_directory)
            throw DomainDiagnostic{
                DomainError::ReadFailed,
                "ENOENT: no such file or directory, lstat '" + to_utf8(part) + "'"};
    }
    return fs::canonical(from_utf8(repo_path));
}
} // namespace
Expected<std::optional<std::string>, DomainDiagnostic> resolve_committed_ontology_dir(
    std::string_view repo_path) noexcept {
    try {
        const auto root = real_repo_path(repo_path);
        for (const auto rel :
             {kCommittedOntologyDirRel, kLegacyOntologyDirRels[0], kLegacyOntologyDirRels[1]}) {
            const auto dir = host::join(repo_path, rel);
            const auto path = from_utf8(dir);
            if (!fs::is_directory(fs::symlink_status(path))) continue;
            const auto child = fs::canonical(path).lexically_relative(root);
            if (!child.empty() && child != "." && *child.begin() != ".." && !child.is_absolute())
                return std::optional(dir);
        }
        return std::optional<std::string>{};
    } catch (const DomainDiagnostic& error) {
        return Unexpected(error);
    } catch (const std::exception& error) {
        return Unexpected(DomainDiagnostic{DomainError::ReadFailed, error.what()});
    }
}
Definitions resolve_builtin_selection(const BuiltinSelection& selection) {
    if (const auto* mode = std::get_if<BuiltinMode>(&selection))
        return *mode == BuiltinMode::All ? builtin_domains : Definitions{};
    const auto& names = std::get<Strings>(selection);
    Definitions result;
    for (const auto& def : builtin_domains)
        if (std::ranges::find(names, def.name) != names.end()) result.push_back(def);
    return result;
}
// Explicit selection takes priority over environment and committed configuration.
Expected<DomainOntology, DomainDiagnostic> load_ontology(
    std::optional<std::string_view> plugin_dir, const LoadOntologyOptions& options) noexcept {
    try {
        DomainOntology result;
        const auto dir = resolve_plugin_dir(plugin_dir);
        for (const auto& def : resolve_builtin_selection(select_builtins(dir, options)))
            result.domains.set(def.name, def);
        if (!dir.empty()) load_dir(result, dir, options);
        return result;
    } catch (const DomainDiagnostic& error) {
        return Unexpected(error);
    } catch (const std::exception& error) {
        return Unexpected(DomainDiagnostic{DomainError::ReadFailed, error.what()});
    }
}
} // namespace anatomia::domains
