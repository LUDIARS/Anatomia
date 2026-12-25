// @spec C++ code-level static checks
#include "code_checks/rules/complexity.hpp"

#include "code_checks/cognitive_complexity.hpp"
#include "code_checks/evidence.hpp"
namespace anatomia::code_checks {
namespace {
using namespace query;
constexpr auto kCategory = CheckCategory::Complexity;

struct MetricView {
    std::string_view rule;
    std::string_view name;
    std::size_t value;
    double threshold;
};
void check_function(std::vector<RawFinding>& out, const AstNode& fn,
                    const CodeCheckThresholds& limits) {
    const auto& body = *fn.child_for_field_name("body");
    const auto lines = body.end_position.row - body.start_position.row + 1;
    const MetricView metrics[]{
        {"cognitive", "cognitive complexity", cognitive_complexity(fn),
         limits.cognitive_complexity},
        {"cyclomatic", "cyclomatic complexity", cyclomatic_complexity(fn),
         limits.cyclomatic_complexity},
        {"function-length", "function body length in lines", lines, limits.function_length},
        {"parameter-count", "parameter count", parameters(fn).size(), limits.parameter_count}};
    for (const auto& metric : metrics) {
        if (static_cast<double>(metric.value) <= metric.threshold) continue;
        const auto text = std::string(metric.name) + " is " + std::to_string(metric.value) +
                          " (limit " + lapilli::json::number_to_js_string(metric.threshold) + ")";
        out.push_back(
            with_measurement(make_finding(kCategory, "complexity/" + std::string(metric.rule),
                                          function_anchor(fn), text, function_name(fn)),
                             metric.value, metric.threshold));
    }
}
std::vector<RawFinding> check_complexity(const CheckedSource& source,
                                         const CodeCheckThresholds& limits) {
    std::vector<RawFinding> out;
    for (const auto* fn : function_definitions(source.root)) check_function(out, *fn, limits);
    return out;
}
} // namespace
const CheckFamily complexity_family{.category = kCategory,
                                    .rules = {{"complexity/cognitive", Severity::Warning},
                                              {"complexity/cyclomatic", Severity::Warning},
                                              {"complexity/function-length", Severity::Warning},
                                              {"complexity/parameter-count", Severity::Warning}},
                                    .check = check_complexity};
} // namespace anatomia::code_checks
