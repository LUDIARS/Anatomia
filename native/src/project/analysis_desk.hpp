// Domain: static-anatomy
// @spec 共通の単位 `analysis`
#pragma once

#include "common/expected.hpp"
#include "project/manager.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::project {

// A complete analysis bound to the content it was made from.
struct DeskAnalysis {
    // The content fingerprint in hex.
    std::string fingerprint;
    // Whether an analysis of the same content was at hand.
    bool cache_hit = false;
    ProjectManager::Context context;
};

struct DeskProblem {
    enum class Kind { UnknownProject, SourceUnreadable, Failed, TimeLimit };
    Kind kind = Kind::Failed;
    // For the local log only. It may name paths on this machine.
    std::string message;
};

using DeskResult = Expected<std::shared_ptr<const DeskAnalysis>, DeskProblem>;

struct AnalysisDeskOptions {
    ProjectManagerOptions manager;
    // Analyses running at once. More requests wait in order.
    std::size_t workers = 2;
    // Counted from the start of the analysis, without the wait.
    std::chrono::milliseconds limit{600'000};
    // Projects whose last analysis stays in memory.
    std::size_t kept = 4;
};

// Analyzes registered projects on its own threads. Requests for one project that arrive before
// its turn share a single analysis. A project never has two running at once.
// Thread-safety: thread-safe. Callbacks run on the desk's threads or inside request() and must not
// wait. An analysis cannot be interrupted, so destruction waits for the ones under way. Requests
// still in line are dropped then without a call.
class AnalysisDesk {
public:
    using Ticket = std::uint64_t;
    struct Events {
        // The turn has come.
        std::function<void()> started;
        // Called once unless the request is withdrawn first.
        std::function<void(const DeskResult&)> finished;
    };

    explicit AnalysisDesk(AnalysisDeskOptions options);
    ~AnalysisDesk();
    AnalysisDesk(const AnalysisDesk&) = delete;
    AnalysisDesk& operator=(const AnalysisDesk&) = delete;

    // Read the registration from disk, so that projects added by a command are found.
    [[nodiscard]] std::optional<Project> find(std::string_view id) const;
    // The last analysis that this desk made of the project, without a wait for a running one.
    struct Latest {
        std::shared_ptr<const DeskAnalysis> analysis;
        // The content is not what was analyzed, or it cannot be read.
        bool stale = false;
    };
    [[nodiscard]] std::optional<Latest> latest(const std::string& project_id) const;
    [[nodiscard]] Ticket request(const std::string& project_id, Events events);
    // Stop waiting. An analysis that nobody waits for is dropped unless it has started.
    void withdraw(Ticket ticket);

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace anatomia::project
