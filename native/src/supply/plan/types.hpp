// Domain: supply-verify
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::supply {

inline constexpr std::string_view kPlanVersion = "plan-v2";
enum class PlanSource { Llm, Deterministic };
enum class PlanStatus { Existing, New };

// Known domain metadata used to assign a task to a repository.
struct PlanDomainCandidate {
    std::string repo;
    std::string name;
    std::string description;
    std::vector<std::string> path_patterns;
    std::size_t implementors = 0;
};

// Named type or API declaration available to a plan item.
struct PlanDataDef {
    enum class Kind { Type, Function };
    Kind kind;
    std::string name;
    std::string path;
};

// Existing implementation and its similarity score.
struct PlanDuplicate {
    std::string name;
    std::string path;
    double score = 0;
};

// Selected example and the evidence supporting its use as a precedent.
struct PlanExemplar {
    std::optional<std::string> anchor;
    std::string name;
    std::string path;
    std::optional<std::string> layer;
    std::size_t references = 0;
};

// Proposed domain description and path membership rules.
struct PlanNewDomain {
    struct Membership {
        std::string path_pattern;
    };
    std::string name;
    std::string description;
    std::vector<Membership> membership;
};

// Planned dependency that conflicts with the layer policy.
struct PlanLayerWarning {
    std::string from_item_id;
    std::string to_item_id;
    std::string from_layer;
    std::string to_layer;
    std::string reason;
};

// One unit of work with dependency IDs, ownership and implementation evidence.
struct PlanItem {
    std::string id;
    std::vector<std::string> depends_on;
    bool ux_critical = false;
    std::string repo;
    std::string domain;
    PlanStatus status = PlanStatus::Existing;
    std::string responsibility;
    std::vector<std::string> planned_paths;
    std::vector<std::string> owned_path_patterns;
    std::vector<std::string> needed_types;
    std::optional<std::string> layer;
    std::optional<PlanNewDomain> new_domain;
    std::vector<PlanDataDef> data_defs;
    std::vector<PlanDuplicate> duplicates;
    std::optional<PlanExemplar> exemplar;
};

// Assignment that still needs a decision and the reason it remains open.
struct PlanUnresolved {
    std::string repo;
    std::string subject;
    std::string reason;
};

// Versioned task decomposition shared by planning and later verification.
struct Plan {
    static constexpr auto kVersion = kPlanVersion;
    std::string task;
    std::string task_hash;
    std::string generated_at;
    std::vector<std::string> repos;
    std::optional<std::string> stored_for_repo;
    PlanSource source = PlanSource::Deterministic;
    std::vector<PlanItem> items;
    std::vector<PlanUnresolved> unresolved;
    std::vector<std::string> questions;
    std::vector<std::string> notes;
    std::vector<PlanLayerWarning> layer_warnings;
};

} // namespace anatomia::supply
