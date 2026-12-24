// Domain: spec-linkage
#include "spec_review/format.hpp"
#include "spec_review/review.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <string>

namespace anatomia::spec_review {
namespace {

static_assert(requires(const SpecReviewReport& report) {
    {
        review_spec("repo")
    } noexcept -> std::same_as<Expected<SpecReviewReport, SpecReviewDiagnostic>>;
    { format_spec_review(report) } -> std::same_as<std::string>;
});

constexpr auto kReview =
    "review evidence retains its criteria and finding while the next review runs";
LAPILLI_TEST(kReview) {
    SpecReviewReport current;
    current.criteria.files.push_back("RULE.md");
    auto& index = current.findings.emplace_back();
    index.kind = SpecReviewFinding::Kind::MissingIndex;
    index.path = "spec/";
    auto& ignored = current.findings.emplace_back();
    ignored.kind = SpecReviewFinding::Kind::GitignoreData;
    ignored.severity = SpecSeverity::High;
    ignored.path = ".gitignore";
    current.summary.findings = current.findings.size();
    current.summary.low = 1;
    current.summary.high = 1;
    const auto saved = current;
    current.findings.clear();
    current.criteria.files.clear();
    LAPILLI_CHECK_EQ(SpecReviewReport::Criteria::kName, "AIFormat");
    LAPILLI_CHECK_EQ(saved.criteria.files.at(0), "RULE.md");
    LAPILLI_CHECK(saved.findings.at(0).kind == SpecReviewFinding::Kind::MissingIndex);
    LAPILLI_CHECK(saved.findings.at(0).severity == SpecSeverity::Low);
    LAPILLI_CHECK(saved.findings.at(1).kind == SpecReviewFinding::Kind::GitignoreData);
    LAPILLI_CHECK(saved.findings.at(1).severity == SpecSeverity::High);
    LAPILLI_CHECK_EQ(saved.findings.at(1).path, ".gitignore");
    LAPILLI_CHECK_EQ(saved.summary.findings, 2U);
    LAPILLI_CHECK_EQ(saved.summary.low, 1U);
    LAPILLI_CHECK_EQ(saved.summary.high, 1U);
}

} // namespace
} // namespace anatomia::spec_review
