// Domain: domain-modeling
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::domains::retune {

// Persisted taxonomy. Paths and optional names are ordered JavaScript RegExp sources.
struct ModulePlan {
    std::string name;
    std::string description;
    std::vector<std::string> paths;
    std::optional<std::vector<std::string>> names;
};

// One domain and its modules in committed order.
struct DomainPlan {
    std::string name;
    std::string description;
    std::vector<ModulePlan> modules;
};

// Versioned project data including an optional sample of unassigned nodes.
struct Taxonomy {
    struct Unassigned {
        std::size_t count = 0;
        std::vector<std::string> sample;
    };

    static constexpr int kVersion = 1;
    std::string project;
    std::size_t iterations = 0;
    std::vector<DomainPlan> domains;
    std::optional<Unassigned> unassigned;
};

// Function-level graph metrics used to rank nodes by size.
struct NodeSummary {
    std::string id;
    std::string name;
    std::string rel_path;
    std::string dir;
    double cyclomatic = 0;
    double fan_in = 0;
    double fan_out = 0;
    double coupling = 0;
    double size = 0;
};

// Aggregate directory weight and representative function names.
struct DirStat {
    std::string dir;
    std::size_t node_count = 0;
    double total_size = 0;
    std::vector<std::string> representatives;
};

// Partition nodes at a common inclusive size threshold.
struct SizeSplit {
    double threshold = 0;
    std::vector<NodeSummary> large;
    std::vector<NodeSummary> small;
};

// Record one step's decisions and whether it used an injected completion.
struct StepLog {
    std::size_t step = 0;
    std::string title;
    bool llm = false;
    std::string summary;
    std::optional<std::vector<std::string>> notes;
};

// Describe the resulting taxonomy, artifacts and human review decision for one pass.
struct RetuneReport {
    std::string project;
    std::size_t iteration = 0;
    Taxonomy taxonomy;
    std::vector<StepLog> steps;
    std::vector<std::string> written;
    std::string ontology_dir;
    bool halt_for_human = false;
    std::vector<std::string> human_review_notes;
};

// The review layer can project its findings into these types without a reverse dependency.
struct DomainReviewDomainStat {
    std::string domain;
    std::size_t internal_edges = 0;
    std::size_t boundary_edges = 0;
    std::optional<double> cohesion; // null for a domain with no incident edge
};

// Identify a function whose neighbors favor a different domain.
struct DomainReviewDriftFinding {
    struct Vote {
        std::string domain;
        std::size_t count = 0;
    };

    std::string name;
    std::string file;
    std::size_t line = 0;
    std::string domain;
    std::string suggested;
    std::vector<Vote> votes;
};

// Capture all domains claiming one function.
struct DomainReviewOverlapFinding {
    std::string name;
    std::string file;
    std::size_t line = 0;
    std::vector<std::string> domains;
};

// Carry only the review evidence consumed by the split and merge steps.
struct DomainReviewSummary {
    std::vector<DomainReviewDomainStat> domains;
    std::vector<DomainReviewDriftFinding> boundary_drift;
    std::vector<DomainReviewOverlapFinding> overlap;
};

// Project-local history of completed passes and their last known timestamp.
struct RetuneState {
    struct HistoryEntry {
        std::size_t iteration = 0;
        std::size_t domains = 0;
        std::size_t modules = 0;
        std::size_t unassigned = 0;
    };

    static constexpr int kVersion = 1;
    std::string project;
    std::size_t iterations = 0;
    std::optional<std::string> last_run_at;
    std::vector<HistoryEntry> history;
};

} // namespace anatomia::domains::retune
