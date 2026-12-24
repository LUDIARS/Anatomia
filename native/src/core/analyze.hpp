// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/detect.hpp"
#include "domains/core/ontology.hpp"
#include "graph/in_memory.hpp"
#include "project/profile.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {
template <class Value>
struct CacheStore;
struct CacheTranscript;
} // namespace anatomia::cache

namespace anatomia::providers {
struct Providers;
} // namespace anatomia::providers

namespace anatomia::spec {
struct SpecLinkResult;
} // namespace anatomia::spec

namespace anatomia::core {

// A subset of source paths or a disabled phase makes the result non-canonical.
struct AnalysisScope {
    std::optional<std::vector<std::string>> paths;
    std::optional<bool> domains;
    std::optional<bool> spec;
};

// Context and ontology consumers exchange the same detection results.
using DomainRole = domains::DomainRole;
using DetectionResult = domains::DetectionResult;

// A recoverable per-file failure retained for diagnostics.
struct SkippedFile {
    std::string file_path;
    std::string reason;
};

// Owned phase outputs. Missing optional phases differ from completed empty phases.
struct AnalysisContext {
    std::string repo_path;
    graph::InMemoryCodeGraph graph;
    std::vector<FileNode> files;
    std::vector<FunctionNode> functions;
    std::optional<project::ProjectProfile> project_profile;
    std::optional<std::vector<SpecClause>> spec_clauses;
    std::optional<std::vector<Link>> links;
    std::optional<std::vector<DetectionResult>> domains;
    std::optional<std::vector<DetectionResult>> policy_results;
    std::optional<std::vector<Rule>> rules;
    std::optional<std::vector<SkippedFile>> skipped;
    std::optional<bool> semantic_linked;
    std::optional<AnalysisScope> partial;
};

class FileAnalysisCache;

using BuiltinMode = domains::BuiltinMode;
using BuiltinSelection = domains::BuiltinSelection;
using PriorFiles = lapilli::OrderedMap<std::string, FileNode>;

// Run configuration and optional reusable resources supplied by the caller.
struct AnalyzeOptions {
    bool quiet = false;
    std::optional<std::string> plugin_dir;
    std::optional<BuiltinSelection> builtins;
    std::optional<std::vector<std::string>> spec_dirs;
    std::optional<std::string> knowledge_write_root;
    std::shared_ptr<const PriorFiles> prior_files;
    std::shared_ptr<cache::CacheStore<std::vector<DetectionResult>>> detection_cache;
    std::shared_ptr<cache::CacheStore<graph::CodeGraph>> graph_cache;
    std::shared_ptr<cache::CacheStore<spec::SpecLinkResult>> spec_link_cache;
    std::shared_ptr<providers::Providers> providers;
    std::shared_ptr<cache::CacheTranscript> transcript;
    std::optional<std::string> session;
    std::optional<AnalysisScope> scope;
    bool retain_ast = false;
    std::shared_ptr<FileAnalysisCache> file_cache;
};

// Diagnostic from an analysis that could not produce a context.
struct AnalysisError {
    std::string message;
};

// Collect files, build the graph and run the enabled domain and linking phases.
[[nodiscard]] Expected<AnalysisContext, AnalysisError> analyze(
    std::string_view repo_path, const AnalyzeOptions& options = AnalyzeOptions{});
// Distinguish a scoped result from a full result eligible for snapshot persistence.
[[nodiscard]] bool is_partial_scope(const std::optional<AnalysisScope>& scope) noexcept;
// Choose the analysis grammar from a source path, including script-family aliases.
[[nodiscard]] Lang lang_for(std::string_view file_path);
// Return outgoing reachable anchors in graph traversal order.
[[nodiscard]] std::vector<AnchorId> get_impact_radius(const AnalysisContext& context,
                                                      const AnchorId& anchor);

} // namespace anatomia::core
