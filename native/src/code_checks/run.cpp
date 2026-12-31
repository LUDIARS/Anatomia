// @spec C++ code-level static checks
#include "code_checks/run.hpp"

#include "code_checks/families.hpp"
#include "code_checks/matching.hpp"
#include "code_checks/syntax.hpp"
#include "dag/parser.hpp"

#include <algorithm>

namespace anatomia::code_checks {
const std::string_view cpp_extensions = R"(\.(?:cc|cpp|cxx|c\+\+|h|hh|hpp|hxx|h\+\+|inl|ipp)$)";

std::string_view to_string(CodeCheckError error) noexcept {
    switch (error) {
        case CodeCheckError::ReadFailed: return "ReadFailed";
        case CodeCheckError::InvalidConfig: return "InvalidConfig";
        case CodeCheckError::ParseFailed: return "ParseFailed";
        case CodeCheckError::InvalidInput: return "InvalidInput";
    }
    return "InvalidInput";
}
namespace {
bool finding_precedes(const CodeFinding& left, const CodeFinding& right) {
    const auto file = matching::compare_names(left.file, right.file);
    if (file != 0) return file < 0;
    if (left.line != right.line) return right.line > left.line;
    if (left.column != right.column) return right.column > left.column;
    return matching::compare_names(left.rule, right.rule) < 0;
}
bool incomplete_parse(const dag::Tree& tree) {
    for (const auto* node : walk(tree.root_node())) {
        const auto* info = tree.node_info(*node);
        if (node->type == "ERROR" || (info && info->is_missing)) return true;
    }
    return false;
}
void append_finding(CodeCheckReport& report, RawFinding raw, Severity level,
                    std::string_view file) {
    CodeFinding item;
    static_cast<FindingEvidence&>(item) = std::move(static_cast<FindingEvidence&>(raw));
    item.file = file;
    item.severity = level;
    report.findings.push_back(std::move(item));
    switch (level) {
        case Severity::Error: ++report.totals.error; break;
        case Severity::Warning: ++report.totals.warning; break;
        case Severity::Info: ++report.totals.info; break;
    }
}
void evaluate_rules(CodeCheckReport& report, const CheckedSource& source,
                    const CodeCheckConfig& config, const RuleSeverities& defaults) {
    for (const CheckFamily& family : check_families) {
        const auto apply_rule_set = family.check;
        for (auto& raw : apply_rule_set(source, config.thresholds)) {
            if (std::ranges::find(config.disabled_rules, raw.rule) != config.disabled_rules.end())
                continue;
            const auto level = config.severity.get_copy(raw.rule).value_or(
                raw.severity.value_or(defaults.get_copy(raw.rule).value_or(Severity::Warning)));
            append_finding(report, std::move(raw), level, source.file);
        }
    }
}
} // namespace

Expected<CodeCheckReport, CodeCheckDiagnostic> run_code_checks(
    std::span<const SourceInput> inputs, const CodeCheckConfig& config) noexcept {
    try {
        CodeCheckReport report;
        report.files = inputs.size();
        const auto defaults = default_severities();
        auto header = matching::compile_pattern(R"(\.(?:h|hh|hpp|hxx|h\+\+|inl|ipp)$)", "i");
        for (const auto& input : inputs) {
            const auto tree = dag::parse(lapilli::text::to_utf16(input.text), Lang::Cpp);
            if (!tree) {
                if (tree.error().code != dag::DagError::SyntaxTooDeep)
                    return Unexpected(
                        CodeCheckDiagnostic{CodeCheckError::ParseFailed, tree.error().message});
                report.parse_errors.push_back(input.file);
                continue;
            }
            if (incomplete_parse(*tree)) report.parse_errors.push_back(input.file);
            const auto lines = matching::split_lines(input.text);
            const CheckedSource source{input.file, input.text, lines, tree->root_node(),
                                       matching::require_match_result(header.test(input.file))};
            evaluate_rules(report, source, config, defaults);
        }
        std::stable_sort(report.findings.begin(), report.findings.end(), finding_precedes);
        return report;
    } catch (const std::exception& error) {
        return Unexpected(CodeCheckDiagnostic{CodeCheckError::ParseFailed, error.what()});
    }
}
} // namespace anatomia::code_checks
