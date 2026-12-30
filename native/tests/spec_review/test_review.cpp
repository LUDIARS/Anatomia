// @spec AIFormat 準拠 spec 構造レビュー
#include "../fs/test_tree.hpp"
#include "spec_review/format.hpp"
#include "spec_review/report.hpp"

namespace anatomia::spec_review {
namespace {
using fs::test::TestTree;
constexpr auto kLayout = "review missing, incomplete and complete layouts without mutating them";
LAPILLI_TEST(kLayout) {
    const TestTree repo;
    const SpecReviewOptions options{repo.root()};
    const auto missing = review_spec(repo.root(), options);
    LAPILLI_CHECK(missing && !missing->spec && missing->grade == SpecGrade::C);
    LAPILLI_CHECK_EQ(missing->findings.size(), 1U);
    LAPILLI_CHECK(format_spec_review(*missing).contains("MISSING_SPEC"));
    LAPILLI_CHECK(format_spec_review(*missing).contains("AIFormat (not found)"));
    repo.write("spec/data/index.md");
    repo.write("spec/faq/faq.md");
    repo.write("spec/plan/README.md");
    const auto partial = review_spec(repo.root(), options);
    LAPILLI_CHECK(partial && partial->grade == SpecGrade::B);
    LAPILLI_CHECK_EQ(partial->summary.low, 6U);
    LAPILLI_CHECK_EQ(partial->summary.empty_categories, std::vector<std::string>{"data"});
    repo.write("spec/ReadMe.md");
    for (const auto* name : {"data", "feature", "interface", "setup", "test"})
        repo.write(std::string("spec/") + name + "/nested/content.MD");
    repo.write("FORMAT_SPEC.md");
    repo.write(".gitignore", "/data/\r\n");
    const auto full = review_spec(repo.root(), options);
    LAPILLI_CHECK(full && full->grade == SpecGrade::A);
    LAPILLI_CHECK_EQ(full->summary.present_categories.size(), 7U);
    LAPILLI_CHECK_EQ(full->criteria.files, std::vector<std::string>{"FORMAT_SPEC.md"});
    LAPILLI_CHECK(full->findings.empty());
}
constexpr auto kOrder = "sort findings by severity, then en-US path and criterion";
LAPILLI_TEST(kOrder) {
    const TestTree repo;
    repo.write("spec/usage/help.md");
    repo.write("spec/data/doc.md");
    repo.write(".gitignore", "  data/ \r\n");
    repo.write("spec/outside.md");
    const auto report = review_spec(repo.root());
    LAPILLI_CHECK(report && report->grade == SpecGrade::C);
    const auto findings = report_json(*report).at("findings");
    LAPILLI_CHECK_EQ(findings.at(0).at("kind"), "GITIGNORE_DATA");
    LAPILLI_CHECK_EQ(findings.at(1).at("kind"), "NONCANONICAL_DIR");
    LAPILLI_CHECK_EQ(findings.at(2).at("kind"), "STRAY_FILE");
    LAPILLI_CHECK_EQ(report->summary.high, 2U);
    LAPILLI_CHECK_EQ(report->summary.medium, 1U);
    LAPILLI_CHECK_EQ(report->summary.low, 5U);
}
} // namespace
} // namespace anatomia::spec_review
