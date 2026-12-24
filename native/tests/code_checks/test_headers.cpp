// Domain: code-checks
#include "code_checks/code_check_cli.hpp"
#include "code_checks/cognitive_complexity.hpp"
#include "code_checks/config.hpp"
#include "code_checks/families.hpp"
#include "code_checks/format.hpp"
#include "code_checks/locals.hpp"
#include "code_checks/rules/comment.hpp"
#include "code_checks/rules/complexity.hpp"
#include "code_checks/rules/declaration.hpp"
#include "code_checks/rules/memory.hpp"
#include "code_checks/rules/obfuscation.hpp"
#include "code_checks/rules/placement.hpp"
#include "code_checks/run.hpp"
#include "code_checks/syntax.hpp"
#include "code_checks/types.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::code_checks {
namespace {

static_assert(std::same_as<decltype(memory_family), const CheckFamily>);
static_assert(std::same_as<decltype(obfuscation_family), const CheckFamily>);
static_assert(std::same_as<decltype(placement_family), const CheckFamily>);
static_assert(std::same_as<decltype(declaration_family), const CheckFamily>);
static_assert(std::same_as<decltype(complexity_family), const CheckFamily>);
static_assert(std::same_as<decltype(comment_family), const CheckFamily>);
static_assert(requires(const AstNode& root, const CodeCheckReport& report,
                       std::span<const SourceInput> files, std::span<const std::string> rules,
                       std::span<const std::string_view> argv) {
    { default_severities() } -> std::same_as<RuleSeverities>;
    {
        load_code_check_config("repo", rules)
    } noexcept -> std::same_as<Expected<CodeCheckConfig, CodeCheckDiagnostic>>;
    { walk(root) } -> std::same_as<AstNode::Children>;
    { local_variables(root) } -> std::same_as<std::vector<LocalVariable>>;
    { cognitive_complexity(root) } -> std::same_as<std::size_t>;
    { cyclomatic_complexity(root) } -> std::same_as<std::size_t>;
    {
        run_code_checks(files)
    } noexcept -> std::same_as<Expected<CodeCheckReport, CodeCheckDiagnostic>>;
    { format_code_check_report(report) } -> std::same_as<std::string>;
    {
        run_code_check_cli(argv)
    } noexcept -> std::same_as<Expected<CodeCheckCliResult, CodeCheckDiagnostic>>;
});

constexpr auto kRecovery = "recovered files and their findings survive the input buffer";
LAPILLI_TEST(kRecovery) {
    CodeCheckReport report;
    {
        const SourceInput source{"unit.cpp", "int f("};
        report.files = 1;
        report.parse_errors.push_back(source.file);
        auto& finding = report.findings.emplace_back();
        finding.file = source.file;
        finding.symbol = "f";
        finding.value = 0;
    }
    const auto& retained = report.findings.at(0);
    LAPILLI_CHECK_EQ(report.parse_errors.at(0), "unit.cpp");
    LAPILLI_CHECK_EQ(retained.file, report.parse_errors.at(0));
    LAPILLI_CHECK_EQ(retained.symbol.value(), "f");
    LAPILLI_CHECK_EQ(retained.value.value(), 0.0);
    LAPILLI_CHECK(!retained.threshold.has_value());
}

} // namespace
} // namespace anatomia::code_checks
