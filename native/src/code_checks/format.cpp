// @spec C++ code-level static checks
#include "code_checks/format.hpp"

#include "code_checks/report.hpp"

#include <array>
#include <format>

namespace anatomia::code_checks {
namespace {
std::string_view severity_name(Severity level) {
    constexpr std::array<std::string_view, 4> kNames{"", "info", "warning", "error"};
    return kNames.at(static_cast<std::size_t>(level));
}
Json finding_json(const CodeFinding& finding) {
    constexpr std::array<std::string_view, 6> kCategories{"memory",      "obfuscation", "placement",
                                                          "declaration", "complexity",  "comment"};
    Json result{{"rule", finding.rule},
                {"category", kCategories.at(static_cast<std::size_t>(finding.category))},
                {"line", finding.line},
                {"column", finding.column},
                {"message", finding.message}};
    if (finding.symbol) result["symbol"] = *finding.symbol;
    if (finding.value) result["value"] = *finding.value;
    if (finding.threshold) result["threshold"] = *finding.threshold;
    result["file"] = finding.file;
    result["severity"] = severity_name(finding.severity);
    return result;
}
} // namespace
Json report_json(const CodeCheckReport& report) {
    auto findings = Json::array();
    for (const auto& item : report.findings) findings.push_back(finding_json(item));
    const auto& totals = report.totals;
    return Json{
        {"version", CodeCheckReport::kVersion},
        {"files", report.files},
        {"findings", std::move(findings)},
        {"totals", {{"error", totals.error}, {"warning", totals.warning}, {"info", totals.info}}},
        {"parseErrors", report.parse_errors}};
}
std::string format_code_check_report(const CodeCheckReport& report) {
    std::string output;
    for (const auto& item : report.findings) {
        output += std::format("{}:{}:{}: {}: {} [{}]", item.file, item.line, item.column,
                              severity_name(item.severity), item.message, item.rule);
        if (item.symbol && !item.symbol->empty()) output += " (" + *item.symbol + ")";
        output += '\n';
    }
    for (const auto& file : report.parse_errors)
        output += file + ": info: syntax not fully parsed; findings may be incomplete [parse]\n";
    const auto& totals = report.totals;
    output += std::format("{} file(s): {} error(s), {} warning(s), {} info\n", report.files,
                          totals.error, totals.warning, totals.info);
    return output;
}
} // namespace anatomia::code_checks
