// @spec AIFormat 準拠 spec 構造レビュー
#include "spec_review/format.hpp"

#include "spec_review/report.hpp"

#include <array>
#include <format>

namespace anatomia::spec_review {
namespace {
std::string_view severity_name(SpecSeverity level) {
    constexpr std::array<std::string_view, 4> kNames{"Critical", "High", "Medium", "Low"};
    return kNames.at(static_cast<std::size_t>(level));
}
std::string_view grade_name(SpecGrade value) {
    constexpr std::array<std::string_view, 4> kNames{"A", "B", "C", "D"};
    return kNames.at(static_cast<std::size_t>(value));
}
std::string join_names(const std::vector<std::string>& values, const std::string& fallback = "-") {
    if (values.empty()) return fallback;
    std::string text;
    for (const auto& value : values) {
        if (!text.empty()) text += ", ";
        text += value;
    }
    return text;
}
} // namespace
std::string_view kind_name(SpecReviewFinding::Kind kind) {
    constexpr std::array<std::string_view, 7> kNames{
        "MISSING_SPEC",     "NONCANONICAL_DIR", "STRAY_FILE",   "GITIGNORE_DATA",
        "MISSING_CATEGORY", "EMPTY_CATEGORY",   "MISSING_INDEX"};
    return kNames.at(static_cast<std::size_t>(kind));
}
Json report_json(const SpecReviewReport& report) {
    const auto& counts = report.summary;
    auto findings = Json::array();
    for (const auto& item : report.findings)
        findings.push_back(Json{{"severity", severity_name(item.severity)},
                                {"kind", kind_name(item.kind)},
                                {"path", item.path},
                                {"message", item.message},
                                {"suggestion", item.suggestion},
                                {"criterion", item.criterion}});
    const Json criteria{{"name", SpecReviewReport::Criteria::kName},
                        {"root", report.criteria.root},
                        {"files", report.criteria.files}};
    const Json summary{{"findings", counts.findings},
                       {"critical", counts.critical},
                       {"high", counts.high},
                       {"medium", counts.medium},
                       {"low", counts.low},
                       {"presentCategories", counts.present_categories},
                       {"missingCategories", counts.missing_categories},
                       {"emptyCategories", counts.empty_categories}};
    return Json{
        {"project", report.project}, {"spec", report.spec}, {"grade", grade_name(report.grade)},
        {"criteria", criteria},      {"summary", summary},  {"findings", std::move(findings)}};
}
std::string format_spec_review(const SpecReviewReport& report) {
    const auto& counts = report.summary;
    std::string output = std::format(
        "Spec review of {}\n  grade={} findings={} critical={} high={} medium={} low={}",
        report.project, grade_name(report.grade), counts.findings, counts.critical, counts.high,
        counts.medium, counts.low);
    output += "\n  criteria=AIFormat (" + join_names(report.criteria.files, "not found") + ")";
    output += "\n  categories=" + join_names(counts.present_categories) +
              " missing=" + join_names(counts.missing_categories) +
              " empty=" + join_names(counts.empty_categories);
    if (!report.findings.empty()) output += "\n\n# Findings";
    for (const auto& item : report.findings) {
        output += "\n  [" + std::string(severity_name(item.severity)) + "] " +
                  std::string(kind_name(item.kind)) + " " + item.path;
        output += "\n      " + item.message + "\n      fix: " + item.suggestion +
                  "\n      criterion: " + item.criterion;
    }
    return output;
}
} // namespace anatomia::spec_review
