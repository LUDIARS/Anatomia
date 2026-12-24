#include "domains/core/regex_source.hpp"

#include "common/js/regex.hpp"
namespace anatomia::domains {
std::optional<std::string> regex_source_problem(std::string_view source) {
    const auto regex = js::Regex::compile(source);
    if (regex) return {};
    auto reason = regex.error().message;
    const auto end = source.find(')');
    if (source.starts_with("(?") && end != std::string_view::npos && end > 2 &&
        source.substr(2, end - 2).find_first_not_of("abcdefghijklmnopqrstuvwxyz") ==
            std::string_view::npos)
        reason += " — インラインフラグ (" + std::string(source.substr(0, end + 1)) +
                  ") は JavaScript では使えません。大文字小文字を無視したい場合は [Aa] "
                  "形式の文字クラスへ展開してください";
    return reason;
}
bool is_valid_regex_source(std::string_view source) { return !regex_source_problem(source); }
std::vector<std::pair<std::string, std::string>> regex_param_entries(const Json* params) {
    std::vector<std::pair<std::string, std::string>> result;
    if (params)
        for (const auto& [key, value] : params->items())
            if (key.ends_with("Pattern") && value.is_string())
                result.emplace_back(key, value.get<std::string>());
    return result;
}
std::vector<InvalidRegexParam> invalid_regex_params(const Json* params) {
    std::vector<InvalidRegexParam> result;
    for (const auto& [key, pattern] : regex_param_entries(params))
        if (auto problem = regex_source_problem(pattern))
            result.push_back({key, pattern, std::move(*problem)});
    return result;
}
} // namespace anatomia::domains
