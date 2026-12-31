#pragma once

#include "common/types.hpp"
#include "review/error.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::review {

enum class RefactoringAction { Move, SplitModule, BreakCycle, Dedupe, LayerFix };
enum class RefactoringSignalRule { Misfit, LowCohesion, LayerViolation, Cycle, StructuralDup };

// Stable target identity and current source position.
struct RefactoringLocation {
    std::string stable_id;
    std::string file;
    std::size_t line = 0;
};

// Rule, action, targets and supporting evidence supplied for identification.
struct RefactoringIdentity {
    struct Evidence {
        std::string metric;
        double value = 0;
        double threshold = 0;
        std::string detail;
    };
    RefactoringSignalRule rule;
    RefactoringAction action;
    std::vector<RefactoringLocation> targets;
    Evidence evidence;
};

// A refactoring candidate with the affected symbols, modules and domains.
struct RefactoringSignal : RefactoringIdentity {
    struct ImpactRadius {
        std::size_t code_symbols = 0;
        std::size_t modules = 0;
        std::size_t domains = 0;
    };
    ImpactRadius impact_radius;
};

// An identified candidate with optional tracking-task status.
struct RefactoringProposal : RefactoringSignal {
    struct Task {
        enum class Status { Open, Done };
        std::string id;
        Status status;
    };
    std::string proposal_id;
    std::optional<Task> task;
};

// The names shared by the report, the task list and the identifier.
[[nodiscard]] std::string to_string(RefactoringSignalRule rule);
[[nodiscard]] std::string to_string(RefactoringAction action);
// Field order of the proposal built in src/review/refactoring-proposals.ts.
[[nodiscard]] Json to_json(const RefactoringProposal& proposal);
// Calculate the reproducible identifier for a refactoring candidate.
[[nodiscard]] ReviewResult<std::string> refactoring_proposal_id(const RefactoringIdentity& signal);
// Convert detected signals into proposals with stable identifiers.
[[nodiscard]] ReviewResult<std::vector<RefactoringProposal>> build_refactoring_proposals(
    std::span<const RefactoringSignal> signals);

} // namespace anatomia::review
