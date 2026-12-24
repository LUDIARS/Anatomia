// Domain: spec-linkage
#pragma once

#include "common/expected.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::spec_review {

enum class SpecSeverity { Critical, High, Medium, Low };
enum class SpecGrade { A, B, C, D };
enum class SpecReviewError : std::uint8_t { ReadFailed, InvalidPath };

// Describe a review failure separately from findings in a completed review.
[[nodiscard]] std::string_view to_string(SpecReviewError error) noexcept;

// Keep the path-specific message for CLI diagnostics.
struct SpecReviewDiagnostic {
    SpecReviewError code{};
    std::string message;
};

// One criterion and its suggested correction at a repository-relative path.
struct SpecReviewFinding {
    enum class Kind {
        MissingSpec,
        NoncanonicalDir,
        StrayFile,
        GitignoreData,
        MissingCategory,
        EmptyCategory,
        MissingIndex,
    };

    SpecSeverity severity = SpecSeverity::Low;
    Kind kind = Kind::MissingSpec;
    std::string path;
    std::string message;
    std::string suggestion;
    std::string criterion;
};

// Findings and grade describe a completed review even when the spec directory is absent.
struct SpecReviewReport {
    struct Criteria {
        static constexpr std::string_view kName = "AIFormat";
        std::string root;
        std::vector<std::string> files;
    };
    struct Summary {
        std::size_t findings = 0;
        std::size_t critical = 0;
        std::size_t high = 0;
        std::size_t medium = 0;
        std::size_t low = 0;
        std::vector<std::string> present_categories;
        std::vector<std::string> missing_categories;
        std::vector<std::string> empty_categories;
    };

    std::string project;
    bool spec = false;
    SpecGrade grade = SpecGrade::A;
    Criteria criteria;
    Summary summary;
    std::vector<SpecReviewFinding> findings;
};

// Optional override for the bundled AIFormat reference directory.
struct SpecReviewOptions {
    std::optional<std::string> aiformat_root;
};

// Review the repository's spec layout and ignore rules without code analysis.
[[nodiscard]] Expected<SpecReviewReport, SpecReviewDiagnostic> review_spec(
    std::string_view repo_path, const SpecReviewOptions& options = SpecReviewOptions{}) noexcept;

} // namespace anatomia::spec_review
