// @spec AIFormat 準拠 spec 構造レビュー
#include "spec_review/review.hpp"

#include "common/js/node_path.hpp"
#include "common/js/text.hpp"
#include "spec_review/report.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <stdexcept>

namespace anatomia::spec_review {
namespace {
using Finding = SpecReviewFinding;
using Kind = Finding::Kind;
using Level = SpecSeverity;
using Names = std::vector<std::string>;
namespace fs = std::filesystem;
using lapilli::fs::from_utf8;
using lapilli::fs::to_utf8;
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif
constexpr std::array<std::string_view, 7> kCanonical{"data", "faq",   "feature", "interface",
                                                     "plan", "setup", "test"};
constexpr std::array<std::string_view, 5> kEvaluated{"data", "feature", "interface", "setup",
                                                     "test"};

bool index_file(std::string_view name) { return name == "readme.md" || name == "index.md"; }
std::string lower_name(std::string_view name) {
    auto key = js::to_lower(name);
    if (!key) throw std::runtime_error(std::string(js::to_string(key.error())));
    return std::move(*key);
}
// The bundled criteria are resolved from Anatomia, independently of the reviewed tree.
SpecReviewReport::Criteria bundled_criteria(const SpecReviewOptions& options) {
    SpecReviewReport::Criteria result;
    const auto package =
        from_utf8(__FILE__).parent_path().parent_path().parent_path().parent_path();
    result.root = options.aiformat_root.value_or(to_utf8(package / "lib" / "aiformat"));
    for (const auto* file : {"FORMAT_SPEC.md", "common/REVIEW_QUALITY.md", "REVIEW.md"}) {
        std::error_code error;
        if (fs::exists(from_utf8(result.root) / file, error)) result.files.emplace_back(file);
    }
    return result;
}
bool has_content(const fs::path& directory) {
    bool found = false;
    try {
        for (const auto& entry : fs::recursive_directory_iterator(directory)) {
            auto name = lower_name(to_utf8(entry.path().filename()));
            const auto separator = name.rfind('\\');
            if (separator != std::string::npos) name.erase(0, separator + 1);
            if (name.ends_with(".md") && !index_file(name)) found = true;
        }
    } catch (const fs::filesystem_error&) {
        return false;
    }
    return found;
}
bool ignores_data(const fs::path& root) {
    const auto data = lapilli::fs::read_file(root / ".gitignore", 0x1fffffe8);
    if (data.status != lapilli::fs::ReadStatus::ok) return false;
    for (const auto& line : lapilli::text::split(lapilli::text::sanitize_utf8(data.bytes), '\n')) {
        const auto rule = lapilli::text::js_trim(line);
        if (rule == "data" || rule == "data/") return true;
    }
    return false;
}
void inspect_entry(SpecReviewReport& report, const fs::path& dir, const std::string& name) {
    auto file = "spec/" + name;
    std::ranges::replace(file, '\\', '/');
    std::error_code error;
    if (fs::is_directory(dir / from_utf8(name), error)) {
        if (std::ranges::find(kCanonical, name) != kCanonical.end())
            report.summary.present_categories.push_back(name);
        else
            report.findings.push_back(
                {Level::High, Kind::NoncanonicalDir, file,
                 "spec/ contains noncanonical category \"" + name + "\".",
                 "Move the document under one of data, faq, feature, interface, plan, setup, or "
                 "test.",
                 "AIFormat FORMAT_SPEC.md §1; scripts/check-spec-structure.mjs NONCANONICAL_DIR"});
    } else if (!index_file(lower_name(name))) {
        report.findings.push_back(
            {Level::Medium, Kind::StrayFile, file,
             "spec/ root contains a file outside category folders: " + name + ".",
             "Keep only README.md or index.md at spec/ root; move durable docs into a category "
             "folder.",
             "AIFormat FORMAT_SPEC.md §1; scripts/check-spec-structure.mjs STRAY_FILE"});
    }
}
void inspect_categories(SpecReviewReport& report, const fs::path& dir) {
    auto& summary = report.summary;
    for (const auto name : kEvaluated) {
        const std::string category(name);
        const auto file = "spec/" + category + "/";
        if (std::ranges::find(summary.present_categories, category) ==
            summary.present_categories.end()) {
            summary.missing_categories.push_back(category);
            report.findings.push_back(
                {Level::Low, Kind::MissingCategory, file,
                 "Evaluated spec category \"" + category + "\" is not present.",
                 "Add the category when it applies; otherwise treat this as a reviewer note rather "
                 "than a structural failure.",
                 "AIFormat FORMAT_SPEC.md §9 and common/REVIEW_QUALITY.md §3"});
        } else if (!has_content(dir / from_utf8(category))) {
            summary.empty_categories.push_back(category);
            report.findings.push_back(
                {Level::Low, Kind::EmptyCategory, file,
                 "Evaluated spec category \"" + category +
                     "\" has no content markdown beyond an index file.",
                 "Add at least one durable spec document for this category, or remove the "
                 "placeholder until it is meaningful.",
                 "AIFormat FORMAT_SPEC.md §9 and common/REVIEW_QUALITY.md §3"});
        }
    }
    const auto& present = summary.present_categories;
    if (std::ranges::find(present, "data") != present.end() && ignores_data(dir.parent_path()))
        report.findings.push_back(
            {Level::High, Kind::GitignoreData, ".gitignore",
             "Unanchored data/ ignore rule also ignores spec/data/.",
             "Change the ignore rule to /data/ so spec/data/ remains tracked.",
             "AIFormat scripts/check-spec-structure.mjs GITIGNORE_DATA"});
}
void inspect_layout(SpecReviewReport& report) {
    const auto dir = from_utf8(report.project) / "spec";
    std::error_code error;
    report.spec = fs::is_directory(dir, error);
    if (!report.spec) {
        report.findings.push_back({Level::High, Kind::MissingSpec, "spec/",
                                   "spec/ directory is missing.",
                                   "Create spec/ and organize durable design docs under data, "
                                   "feature, interface, setup, and test.",
                                   "AIFormat FORMAT_SPEC.md §1 and common/REVIEW_QUALITY.md §3"});
        return;
    }
    Names entries;
    for (const auto& entry : fs::directory_iterator(dir))
        entries.push_back(to_utf8(entry.path().filename()));
    std::ranges::sort(entries, [](const auto& lhs, const auto& rhs) {
        return lapilli::text::js_compare(lhs, rhs) < 0;
    });
    for (const auto& name : entries) inspect_entry(report, dir, name);
    if (std::ranges::none_of(entries,
                             [](const auto& name) { return index_file(lower_name(name)); }))
        report.findings.push_back(
            {Level::Low, Kind::MissingIndex, "spec/",
             "spec/ has no README.md or index.md navigation file.",
             "Add spec/README.md or spec/index.md as a short index for the categorized specs.",
             "AIFormat FORMAT_SPEC.md §1 root index allowance"});
    inspect_categories(report, dir);
}
int compare_names(std::string_view left, std::string_view right) {
    const auto order = js::locale_compare(left, right);
    if (!order) throw std::runtime_error(std::string(js::to_string(order.error())));
    return *order;
}
// Rank findings once and derive grade and counts from that same result.
void summarize_findings(SpecReviewReport& report) {
    std::stable_sort(report.findings.begin(), report.findings.end(),
                     [](const Finding& lhs, const Finding& rhs) {
                         if (lhs.severity != rhs.severity) return rhs.severity > lhs.severity;
                         const auto order = compare_names(lhs.path, rhs.path);
                         if (order != 0) return order < 0;
                         return compare_names(kind_name(lhs.kind), kind_name(rhs.kind)) < 0;
                     });
    auto& counts = report.summary;
    counts.findings = report.findings.size();
    for (const auto& item : report.findings) {
        switch (item.severity) {
            case Level::Critical: ++counts.critical; break;
            case Level::High: ++counts.high; break;
            case Level::Medium: ++counts.medium; break;
            case Level::Low: ++counts.low; break;
        }
    }
    if (counts.critical)
        report.grade = SpecGrade::D;
    else if (counts.high)
        report.grade = SpecGrade::C;
    else if (counts.findings)
        report.grade = SpecGrade::B;
}
} // namespace
std::string_view to_string(SpecReviewError error) noexcept {
    return error == SpecReviewError::ReadFailed ? "ReadFailed" : "InvalidPath";
}
Expected<SpecReviewReport, SpecReviewDiagnostic> review_spec(
    std::string_view repo_path, const SpecReviewOptions& options) noexcept {
    try {
        const auto root = path::resolve(repo_path);
        if (!root || repo_path.contains('\0') ||
            (options.aiformat_root && options.aiformat_root->contains('\0')))
            return Unexpected(
                SpecReviewDiagnostic{SpecReviewError::InvalidPath, "invalid spec review path"});
        SpecReviewReport report;
        report.project = *root;
        report.criteria = bundled_criteria(options);
        inspect_layout(report);
        summarize_findings(report);
        return report;
    } catch (const std::exception& error) {
        return Unexpected(SpecReviewDiagnostic{SpecReviewError::ReadFailed, error.what()});
    }
}
} // namespace anatomia::spec_review
