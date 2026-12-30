// @spec C++ code-level static checks
#include "code_checks/config.hpp"

#include "common/js/object.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <stdexcept>

namespace anatomia::code_checks {
const CodeCheckThresholds default_thresholds{};
const CodeCheckConfig default_config{};
namespace {
using Limits = CodeCheckThresholds;
// Only the numeric keys of the v1 config may change these thresholds.
double& numeric_threshold(Limits& limits, const std::string& key) {
    if (key == "shortIdentifierMaxLength") return limits.short_identifier_max_length;
    if (key == "functionMacrosPerFile") return limits.function_macros_per_file;
    if (key == "maxLineLength") return limits.max_line_length;
    if (key == "statementsPerLine") return limits.statements_per_line;
    if (key == "declarationDistance") return limits.declaration_distance;
    if (key == "cognitiveComplexity") return limits.cognitive_complexity;
    if (key == "cyclomaticComplexity") return limits.cyclomatic_complexity;
    if (key == "functionLength") return limits.function_length;
    if (key == "parameterCount") return limits.parameter_count;
    if (key == "commentRequiredComplexity") return limits.comment_required_complexity;
    throw std::invalid_argument("unknown threshold '" + key + "'");
}
CodeCheckDiagnostic invalid_config(std::string message) {
    return {CodeCheckError::InvalidConfig, std::string(kCodeCheckConfigPath) + ": " + message};
}
std::vector<std::string> string_list(const Json& array, const std::string& key) {
    if (!array.is_array() ||
        !std::ranges::all_of(array, [](const Json& item) { return item.is_string(); }))
        throw std::invalid_argument(key + " must be an array of strings");
    return array.get<std::vector<std::string>>();
}
// An allow-list replaces the default list and requires string elements.
void apply_thresholds(Limits& limits, const Json& object) {
    if (!object.is_object()) throw std::invalid_argument("thresholds must be an object");
    for (const auto& [key, value] : object.items()) {
        if (key == "shortIdentifierAllow") {
            limits.short_identifier_allow = string_list(value, "thresholds.shortIdentifierAllow");
            continue;
        }
        auto& target = numeric_threshold(limits, key);
        const auto number = lapilli::json::js_number_value(value);
        if (!lapilli::js_math::js_is_integer(number) || number < 0)
            throw std::invalid_argument("threshold '" + key + "' must be a non-negative integer");
        target = number;
    }
}
void apply_overrides(RuleSeverities& levels, const Json& object) {
    if (!object.is_object())
        throw std::invalid_argument("severity must be an object of rule id -> error|warning|info");
    for (const auto& [key, value] : object.items()) {
        if (value == "error")
            levels.set(key, Severity::Error);
        else if (value == "warning")
            levels.set(key, Severity::Warning);
        else if (value == "info")
            levels.set(key, Severity::Info);
        else
            throw std::invalid_argument("severity for '" + key +
                                        "' must be error, warning or info");
    }
}
// Match the order in which Node reports the first invalid setting.
CodeCheckConfig validated_config(Json doc, std::span<const std::string> known_rules) {
    if (!doc.is_object()) throw std::invalid_argument("must be a JSON object");
    js::order_keys(doc);
    for (const auto& key : doc.items()) {
        if (key.key() != "thresholds" && key.key() != "disabledRules" && key.key() != "severity")
            throw std::invalid_argument("unknown field '" + key.key() + "'");
    }
    CodeCheckConfig result;
    if (doc.contains("disabledRules"))
        result.disabled_rules = string_list(doc.at("disabledRules"), "disabledRules");
    if (doc.contains("severity")) apply_overrides(result.severity, doc.at("severity"));
    const auto validate_rule = [&](const std::string& name) {
        if (std::ranges::find(known_rules, name) == known_rules.end())
            throw std::invalid_argument("unknown rule '" + name + "'");
    };
    for (const auto& name : result.disabled_rules) validate_rule(name);
    for (const auto& name : result.severity.keys()) validate_rule(name);
    if (doc.contains("thresholds")) apply_thresholds(result.thresholds, doc.at("thresholds"));
    return result;
}
// Lapilli remains the only decoder and enforces its original limits. Translate
// syntax diagnostics from its pinned JSON backend for the Node CLI.
std::size_t read_count(std::string_view message, std::string_view label) {
    const auto start = message.find(label);
    if (start == std::string_view::npos) return 0;
    const auto number = message.substr(start + label.size());
    std::size_t result = 0;
    const auto parsed = std::from_chars(number.data(), number.data() + number.size(), result);
    return parsed.ec == std::errc{} ? result : 0;
}
std::size_t byte_at(std::string_view text, std::string_view diagnostic) {
    const auto line = read_count(diagnostic, "at line ");
    const auto column = read_count(diagnostic, ", column ");
    std::size_t offset = 0;
    for (std::size_t i = 1; i < line; ++i) {
        const auto next = text.find('\n', offset);
        if (next == std::string_view::npos) return text.size();
        offset = next + 1;
    }
    if (column == 0) return offset == 0 ? 0 : offset - 1;
    return offset + std::min(text.size() - offset, column - 1);
}
// V8 counts UTF-16 code units and treats CRLF as one line break.
std::string error_location(std::string_view prefix) {
    std::size_t line = 1;
    std::size_t start = 0;
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        if (prefix[i] != '\n' && prefix[i] != '\r') continue;
        if (prefix[i] == '\r' && i + 1 < prefix.size() && prefix[i + 1] == '\n') ++i;
        start = i + 1;
        ++line;
    }
    return " at position " + std::to_string(lapilli::text::js_length(prefix)) + " (line " +
           std::to_string(line) + " column " +
           std::to_string(lapilli::text::js_length(prefix.substr(start)) + 1) + ")";
}
std::string token_error(std::string_view text, std::size_t offset) {
    if (offset >= text.size()) return "Unexpected end of JSON input";
    if (text == "undefined" || text == "[object Object]" || text == "NaN" || text == "Infinity")
        return "\"" + std::string(text) + "\" is not valid JSON";
    const auto index = static_cast<long long>(lapilli::text::js_length(text.substr(0, offset)));
    const auto length = static_cast<long long>(lapilli::text::js_length(text));
    const auto first = length > 20 ? std::max(0LL, index - 10) : 0;
    const auto last = length > 20 ? std::min(length, index + 10) : length;
    const auto sample = lapilli::text::js_slice(text, first, last);
    const auto token = lapilli::text::js_slice(text, index, index + 1);
    return "Unexpected token '" + token + "', " + (first > 0 ? "..." : "") + "\"" + sample + "\"" +
           (last < length ? "..." : "") + " is not valid JSON";
}
// A complete lookahead token is reported at its last byte by the backend.
std::size_t lookahead_start(std::string_view text, std::size_t offset, std::string_view reason) {
    if (offset >= text.size()) return offset;
    if (reason.contains("unexpected true literal") || reason.contains("unexpected null literal"))
        return offset - std::min(offset, std::size_t{3});
    if (reason.contains("unexpected false literal"))
        return offset - std::min(offset, std::size_t{4});
    if (reason.contains("unexpected string literal") && offset != 0) {
        const auto quote = text.rfind('"', offset - 1);
        if (quote != std::string_view::npos) return quote;
    }
    return offset;
}
std::string key_error(std::string_view text, std::size_t offset) {
    const auto prefix = text.substr(0, offset);
    const auto delimiter = prefix.find_last_of("{,");
    const auto index = delimiter == std::string_view::npos ? 0 : delimiter + 1;
    const auto start = text.find_first_not_of(" \t\r\n", index);
    const auto pos = std::min(start, offset);
    const bool initial = delimiter != std::string_view::npos && text[delimiter] == '{';
    return std::string(initial ? "Expected property name or '}' in JSON"
                               : "Expected double-quoted property name in JSON") +
           error_location(text.substr(0, pos));
}
// Match the diagnostic prefix, excluding the source excerpt attached by the decoder.
std::string_view syntax_reason(std::string_view reason) {
    if (reason.contains("missing closing quote")) return "Unterminated string in JSON";
    if (reason.contains("control character"))
        return "Bad control character in string literal in JSON";
    if (reason.contains("forbidden character after backslash"))
        return "Bad escaped character in JSON";
    if (reason.contains("4 hex digits")) return "Bad Unicode escape in JSON";
    if (reason.contains("digit after '-'")) return "No number after minus sign in JSON";
    if (reason.contains("digit after '.'")) return "Unterminated fractional number in JSON";
    if (reason.contains("digit after exponent")) return "Exponent part is missing a number in JSON";
    if (reason.contains("parsing object separator"))
        return "Expected ':' after property name in JSON";
    if (reason.contains("parsing object -"))
        return "Expected ',' or '}' after property value in JSON";
    if (reason.contains("parsing array -"))
        return "Expected ',' or ']' after array element in JSON";
    return {};
}
// Some V8 messages identify the token, others require the exact line and column.
std::string syntax_message(std::string_view text, std::string_view diagnostic) {
    const auto offset = byte_at(text, diagnostic);
    const auto reason = diagnostic.substr(0, diagnostic.find("; last read:"));
    if (reason.contains("parsing object key") && !reason.contains("invalid string"))
        return key_error(text, offset);
    if (offset == text.size() && reason.contains("after backslash"))
        return "Unexpected end of JSON input";
    const auto pos = lookahead_start(text, offset, reason);
    const auto prefix = text.substr(0, pos);
    if (reason.contains("unexpected number literal") && prefix.ends_with('0'))
        return "Unexpected number in JSON" + error_location(prefix);
    const auto message = syntax_reason(reason);
    if (!message.empty()) return std::string(message) + error_location(prefix);
    if (diagnostic.ends_with("expected end of input"))
        return "Unexpected non-whitespace character after JSON" + error_location(prefix);
    return token_error(text, pos);
}
Expected<CodeCheckConfig, CodeCheckDiagnostic> decode_config(
    std::string_view text, std::span<const std::string> known_rules) {
    if (text.starts_with("\xef\xbb\xbf"))
        return Unexpected(invalid_config("invalid JSON (" + token_error(text, 0) + ")"));
    try {
        return parse_code_check_config(lapilli::json::parse(text), known_rules);
    } catch (const lapilli::json::JsonError& error) {
        const auto reason = error.kind() == lapilli::json::JsonErrorKind::invalid
                                ? syntax_message(text, error.what())
                                : std::string(error.what());
        return Unexpected(invalid_config("invalid JSON (" + reason + ")"));
    }
}
} // namespace
Expected<CodeCheckConfig, CodeCheckDiagnostic> parse_code_check_config(
    const Json& json, std::span<const std::string> known_rules) noexcept {
    try {
        return validated_config(json, known_rules);
    } catch (const std::exception& error) {
        return Unexpected(invalid_config(error.what()));
    }
}
// Only a genuinely absent settings file selects the defaults.
Expected<CodeCheckConfig, CodeCheckDiagnostic> load_code_check_config(
    std::string_view repo_root, std::span<const std::string> known_rules) noexcept {
    try {
        if (repo_root.contains('\0'))
            return Unexpected(
                CodeCheckDiagnostic{CodeCheckError::InvalidInput, "invalid repository path"});
        const auto file =
            lapilli::fs::from_utf8(repo_root) / lapilli::fs::from_utf8(kCodeCheckConfigPath);
        const auto data = lapilli::fs::read_file(file, lapilli::json::JsonLimits{}.max_bytes);
        if (data.status == lapilli::fs::ReadStatus::missing) {
            std::error_code error;
            const auto status = std::filesystem::status(file, error);
            if (error == std::errc::no_such_file_or_directory ||
                (!error && !std::filesystem::exists(status)))
                return default_config;
            if (error)
                return Unexpected(
                    CodeCheckDiagnostic{CodeCheckError::ReadFailed,
                                        lapilli::fs::to_utf8(file) + ": " + error.message()});
        }
        if (data.status != lapilli::fs::ReadStatus::ok)
            return Unexpected(CodeCheckDiagnostic{CodeCheckError::ReadFailed, data.error});
        return decode_config(lapilli::text::sanitize_utf8(data.bytes), known_rules);
    } catch (const std::exception& error) {
        return Unexpected(CodeCheckDiagnostic{CodeCheckError::ReadFailed, error.what()});
    }
}
} // namespace anatomia::code_checks
