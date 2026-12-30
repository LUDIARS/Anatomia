// @spec C++ code-level static checks
#include "code_checks/rules/placement.hpp"

#include "code_checks/evidence.hpp"
#include "code_checks/locals.hpp"
namespace anatomia::code_checks {
namespace {
using namespace query;
constexpr auto kCategory = CheckCategory::Placement;

// Relocating into a loop body would repeat initialization on each iteration.
const AstNode* child_block(const AstNode& scope, const AstNode& use) {
    const AstNode* candidate = nullptr;
    for (const auto* node = &use; node && node != &scope; node = node->parent)
        if (node->type == "compound_statement") candidate = node;
    if (!candidate) return nullptr;
    for (const auto* ancestor = candidate->parent; ancestor && ancestor != &scope;
         ancestor = ancestor->parent)
        if (is_loop(ancestor)) return nullptr;
    return candidate;
}
void inspect_placement(std::vector<RawFinding>& out, const LocalVariable& local,
                       const SyntaxNodes& uses, const std::string& symbol, double limit) {
    if (uses.empty()) return;
    const auto gap = uses.front()->start_position.row - local.declaration.get().end_position.row;
    const auto quoted = "`" + local.name + "`";
    if (static_cast<double>(gap) > limit) {
        const auto message = quoted + " is declared " + std::to_string(gap) +
                             " lines before its first use; declare it where it is needed";
        out.push_back(with_measurement(make_finding(kCategory, "placement/declaration-distance",
                                                    local.identifier, message, symbol),
                                       gap, limit));
    }
    if (local.is_static || local.scope.get().type != "compound_statement") return;
    const auto* block = child_block(local.scope, *uses.front());
    if (block &&
        std::ranges::all_of(uses, [&](const auto* use) { return contains(*block, *use); })) {
        const auto message = quoted + " is only used inside the block at line " +
                             std::to_string(position(*block).line) + "; declare it there";
        out.push_back(
            make_finding(kCategory, "placement/narrow-scope", local.identifier, message, symbol));
    }
}
std::vector<RawFinding> check_placement(const CheckedSource& source,
                                        const CodeCheckThresholds& limits) {
    std::vector<RawFinding> out;
    for (const auto* fn : function_definitions(source.root)) {
        const auto symbol = function_name(*fn);
        const auto locals = local_variables(*fn);
        for (const auto& local : locals) {
            auto uses = uses_of(local, locals);
            std::erase_if(uses, [fn](const AstNode* identifier) {
                return inside_nested_lambda(*identifier, *fn);
            });
            inspect_placement(out, local, uses, symbol, limits.declaration_distance);
        }
    }
    return out;
}
} // namespace
const CheckFamily placement_family{.category = kCategory,
                                   .rules = {{"placement/declaration-distance", Severity::Warning},
                                             {"placement/narrow-scope", Severity::Info}},
                                   .check = check_placement};
} // namespace anatomia::code_checks
