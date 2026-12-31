#pragma once

#include "common/expected.hpp"
#include "knowledge/domain_correspondence/types.hpp"
#include "review/refactoring_proposals.hpp"

#include <lapilli/json.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::web_cache {
using lapilli::Json;

// The schema of web/manifest.json and of every web/<view>.json envelope.
inline constexpr int kSchemaVersion = 6;

// Views in render order, which is also the order of the manifest and of its counts.
inline constexpr std::array<std::string_view, 13> kViews{
    "graph",      "domain-view",     "business-domain-view", "program-domain-view",
    "scene-view", "entrypoint-view", "access-patterns",      "hotspots",
    "spec-links", "domains",         "scene-modules",        "search-corpus",
    "domain-map"};

// The message is the text of the Error that the Node version raises.
struct CacheError {
    std::string message;
};
template <class T>
using CacheResult = Expected<T, CacheError>;

// A symbol or clause with its optional line. Knowledge evidence has the same shape.
using SourceRef = knowledge::DomainCorrespondenceSource;

// One approved context-map edge between two business domains.
struct BusinessDomainRelation {
    std::string from;
    std::string to;
    std::string relation;
    std::string rationale;
};

// An approved business domain with its specification, implementation and scenes.
struct BusinessDomain {
    struct Boundary {
        std::vector<std::string> in_scope;
        std::vector<std::string> out_of_scope;
    };
    struct SpecRef {
        std::string id;
        std::string heading;
        std::string excerpt;
        std::string file;
        std::optional<std::size_t> line;
    };
    struct Program {
        std::string program_domain_id;
        std::size_t weight = 0;
        std::vector<SourceRef> code_symbols;
    };
    std::string id;
    std::string name;
    std::string purpose;
    Boundary boundary;
    std::string_view status = "missing";
    std::optional<std::string> parent_id;
    std::vector<std::string> child_ids;
    std::vector<SpecRef> spec_refs;
    std::vector<Program> program_domains;
    std::vector<std::string> related_scene_ids;
    std::vector<std::string> related_domain_ids;
    bool ux_critical = false;
};

// The business hierarchy, its context map and the code that no business domain owns.
struct BusinessDomainView {
    struct Unlinked {
        std::string program_domain_id;
        std::size_t code_symbol_count = 0;
        std::vector<SourceRef> code_symbols;
    };
    std::vector<BusinessDomain> domains;
    std::vector<BusinessDomainRelation> relations;
    std::vector<Unlinked> unlinked_program_domains;
};

// Weighted dependency between two modules.
struct ModuleDependency {
    std::string from_module_id;
    std::string to_module_id;
    std::size_t weight = 0;
};

// A derived program domain with the quality of its modules and its business owners.
struct ProgramDomainDetail {
    struct Module {
        std::string module_id;
        std::optional<double> cohesion;
        std::size_t misfit_count = 0;
    };
    std::string id;
    std::string layer;
    std::vector<std::string> module_ids;
    std::vector<std::string> code_symbol_ids;
    std::optional<double> cohesion;
    double modularity = 0;
    std::size_t misfit_count = 0;
    std::vector<Module> modules;
    std::vector<ModuleDependency> module_dependencies;
    std::vector<knowledge::ProgramToBusinessCorrespondence> business_domains;
    std::size_t unlinked_code_symbol_count = 0;
    std::vector<SourceRef> unlinked_code_symbols;
};

// Program domains by layer with their dependencies and refactoring proposals.
struct ProgramDomainView {
    struct Layer {
        std::string layer;
        std::vector<ProgramDomainDetail> domains;
    };
    struct Diagnostic {
        std::string module_id;
        std::vector<std::string> symbol_ids;
    };
    struct Dependency {
        std::string from;
        std::string to;
        std::size_t weight = 0;
        bool layer_violation = false;
        std::vector<ModuleDependency> modules;
    };
    std::vector<Layer> layers;
    std::vector<Diagnostic> diagnostics;
    // The class view of the graph, already in its wire form.
    Json class_diagram;
    std::vector<Dependency> dependencies;
    double modularity = 0;
    std::vector<review::RefactoringProposal> proposals;
};

} // namespace anatomia::web_cache
