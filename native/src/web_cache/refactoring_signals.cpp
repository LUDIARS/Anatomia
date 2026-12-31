#include "web_cache/refactoring_signals.hpp"

#include "common/js/node_path.hpp"
#include "core/analyze.hpp"
#include "frameworks/scan_text.hpp"
#include "review/build.hpp"

#include <algorithm>
#include <unordered_set>
#include <utility>

namespace anatomia::web_cache {
namespace {
#ifdef _WIN32
namespace paths = node_path::win32;
#else
namespace paths = node_path::posix;
#endif
using review::RefactoringAction;
using review::RefactoringLocation;
using review::RefactoringSignal;
using review::RefactoringSignalRule;
constexpr double kLowCohesion = 0.5;

std::string module_name(const core::AnalysisContext& ctx, std::string_view module) {
    auto name = repo_path_of(ctx, module);
    if (name.starts_with("./")) name.erase(0, 2);
    return name;
}

// Finds the source position of a function by its anchor.
class Locations {
public:
    explicit Locations(const core::AnalysisContext& ctx) : ctx_(ctx) {
        for (const auto& fn : ctx.functions)
            if (fn.id) functions_.try_emplace(fn.id->value, &fn);
    }
    [[nodiscard]] RefactoringLocation of(const std::string& anchor) const {
        const auto found = functions_.find(anchor);
        if (found == functions_.end()) return {anchor, "", 0};
        const auto& range = found->second->source_range;
        return {anchor, repo_path_of(ctx_, range.file_path), range.start.line + 1};
    }

private:
    const core::AnalysisContext& ctx_;
    std::unordered_map<std::string_view, const FunctionNode*> functions_;
};

RefactoringSignal signal(RefactoringSignalRule rule, RefactoringAction action,
                         std::vector<RefactoringLocation> targets,
                         review::RefactoringIdentity::Evidence evidence,
                         RefactoringSignal::ImpactRadius impact) {
    RefactoringSignal result;
    result.rule = rule;
    result.action = action;
    result.targets = std::move(targets);
    result.evidence = std::move(evidence);
    result.impact_radius = impact;
    return result;
}

RefactoringSignal low_cohesion(const core::AnalysisContext& ctx, const Locations& locations,
                               const modules::ModuleCohesion& item,
                               const modules::ModuleUnit* module) {
    const auto name = module_name(ctx, item.module_id);
    RefactoringLocation target{"module:" + name, "", 1};
    if (module != nullptr && !module->anchors.empty()) {
        const auto member = locations.of(module->anchors.front().value);
        target.file = member.file;
        if (member.line != 0) target.line = member.line;
    } else if (module != nullptr && !module->files.empty()) {
        target.file = repo_path_of(ctx, module->files.front());
    }
    return signal(RefactoringSignalRule::LowCohesion, RefactoringAction::SplitModule,
                  {std::move(target)}, {"cohesion", item.cohesion, kLowCohesion, "module " + name},
                  {item.size, 1, 1});
}

std::vector<RefactoringLocation> locations_of(std::span<const review::ReviewLocation> rows) {
    std::vector<RefactoringLocation> result;
    for (const auto& row : rows) result.push_back({row.anchor.value, row.file, row.line});
    return result;
}

void add_review(std::vector<RefactoringSignal>& signals, const review::ReviewReport& report) {
    for (const auto& cycle : report.cycles)
        signals.push_back(
            signal(RefactoringSignalRule::Cycle, RefactoringAction::BreakCycle, locations_of(cycle),
                   {"cycle-members", static_cast<double>(cycle.size()), 0, "review/cycle"},
                   {cycle.size(), cycle.size(), 0}));
    for (const auto& dup : report.structural_dup)
        signals.push_back(
            signal(RefactoringSignalRule::StructuralDup, RefactoringAction::Dedupe,
                   locations_of(dup.copies),
                   {"duplicate-copies", static_cast<double>(dup.copies.size()), 1, dup.name},
                   {dup.copies.size(), dup.copies.size(), 0}));
}
} // namespace

std::string repo_path_of(const core::AnalysisContext& ctx, std::string_view file) {
    std::string path = paths::is_absolute(file) ? frameworks::scan::relative(ctx.repo_path, file)
                                                : std::string{file};
    std::ranges::replace(path, '\\', '/');
    return path;
}

std::vector<RefactoringSignal> refactoring_signals(const core::AnalysisContext& ctx,
                                                   const modules::ModuleEvaluation& evaluation,
                                                   std::span<const LayerViolation> violations,
                                                   const ModuleOfAnchor& modules,
                                                   const review::ReviewReport* review) {
    const Locations locations{ctx};
    std::vector<RefactoringSignal> signals;
    for (const auto& misfit : evaluation.misfits)
        signals.push_back(signal(RefactoringSignalRule::Misfit, RefactoringAction::Move,
                                 {locations.of(misfit.anchor.value)},
                                 {"external-ties", static_cast<double>(misfit.attracted_ties),
                                  static_cast<double>(misfit.home_ties),
                                  misfit.name + ": " + module_name(ctx, misfit.home_module) +
                                      " -> " + module_name(ctx, misfit.attracted_to)},
                                 {1, 2, 0}));
    std::unordered_map<std::string_view, const modules::ModuleUnit*> units;
    for (const auto& module : evaluation.modules) units.try_emplace(module.id, &module);
    for (const auto& item : evaluation.cohesion) {
        if (!(item.cohesion < kLowCohesion)) continue;
        const auto module = units.find(item.module_id);
        signals.push_back(
            low_cohesion(ctx, locations, item, module == units.end() ? nullptr : module->second));
    }
    for (const auto& violation : violations) {
        std::vector<RefactoringLocation> targets;
        std::unordered_set<std::string> spanned;
        for (const auto& anchor : violation.anchors) {
            targets.push_back(locations.of(anchor));
            if (const auto found = modules.find(anchor); found != modules.end())
                spanned.insert(found->second);
        }
        const auto count = targets.size();
        signals.push_back(signal(RefactoringSignalRule::LayerViolation, RefactoringAction::LayerFix,
                                 std::move(targets),
                                 {"layer-edge-weight", static_cast<double>(violation.weight), 0,
                                  violation.from + " -> " + violation.to},
                                 {count, spanned.size(), 2}));
    }
    if (review != nullptr) add_review(signals, *review);
    return signals;
}

} // namespace anatomia::web_cache
