// Domain: static-anatomy
#pragma once

#include "common/types.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::entrypoints {

enum class EntryPointError : std::uint8_t { Config, Pattern, Source, Graph, Digest };
// Return a stable diagnostic label for an entry point failure.
[[nodiscard]] std::string_view to_string(EntryPointError error) noexcept;

// Preserve the original diagnostic, including the field or regular expression that failed.
struct EntryPointFailure {
    EntryPointError code;
    std::string message;
};

enum class EntryClass {
    Process,
    HttpRoute,
    CliCommand,
    EventHandler,
    Scheduled,
    FrameworkLifecycle,
    Screen,
    Explicit
};
enum class EntryDetectorName {
    ExplicitConfig,
    ExplicitAnnotation,
    ProcessMain,
    HttpRoute,
    CliCommand,
    EventHandler,
    Scheduled,
    FrameworkLifecycle,
    Screen
};

// Evidence supplied by one detector before folding by anchor.
struct EntryPointSeed {
    AnchorId anchor;
    EntryClass entry_class;
    EntryDetectorName detector;
    std::string reason;
    std::optional<std::string> phase;
};

// Stable identifier and source location of a candidate entry symbol.
struct EntryPointSymbol {
    AnchorId anchor;
    std::string name;
    std::string path;
    std::size_t line = 0;
};

// Merged entry classifications and their supporting detector evidence.
struct EntryPoint {
    std::string id; // Stable symbol anchor, never the display name or path.
    std::vector<EntryClass> classes;
    std::vector<EntryDetectorName> detector;
    EntryPointSymbol symbol;
    std::optional<std::string> phase;
    std::vector<std::string> reasons;
};

enum class EntryPointDiagnosticKind { MaxDepth, NoEntryDetected, ConfigInvalid };

// A traversal or configuration diagnostic, optionally tied to one entry.
struct EntryPointDiagnostic {
    EntryPointDiagnosticKind kind;
    std::string message;
    std::optional<std::string> entry_id;
};

// Edge kinds and depth limit used when deriving reachability.
struct EntryPointTraversal {
    std::vector<EdgeKind> edge_kinds{EdgeKind::Calls};
    double max_depth = 64;
};

// Optional symbol, path and pattern constraints for configuration matching.
struct EntryPointRule {
    std::optional<std::string> symbol;
    std::optional<std::string> path_glob;
    std::optional<std::string> name_pattern;
    std::optional<EntryClass> entry_class; // JSON key "class"
};

// Test policy, explicit overrides and graph traversal settings.
struct EntryPointConfig {
    bool include_tests = false;
    std::vector<EntryPointRule> include{};
    std::vector<EntryPointRule> exclude{};
    EntryPointTraversal traversal{};
};

// Detected roots with their effective configuration and diagnostics.
struct EntryPointManifest {
    std::vector<EntryPoint> entries;
    std::vector<EntryPointDiagnostic> diagnostics;
    EntryPointConfig config;
};

// An unresolved outgoing call on the boundary of the reachable graph.
struct EntryPointFrontier {
    std::string callee_name;
    std::optional<std::string> receiver_type;
    UnresolvedReason reason;
};

// Per-root reachability counts and activated business and program domains.
struct EntryPointSummary {
    struct Domains {
        std::vector<std::string> business;
        std::vector<std::string> program;
    };

    std::string id;
    std::vector<EntryClass> classes;
    std::vector<EntryDetectorName> detector;
    EntryPointSymbol symbol;
    std::optional<std::string> phase;
    std::size_t reached = 0;
    std::size_t max_distance = 0;
    Domains activates_domains;
    std::size_t frontier_count = 0;
};

// Reachable symbol with distance and predecessor evidence per root.
struct EntryPointNode {
    std::string anchor;
    std::string name;
    std::string path;
    std::vector<std::string> reached_from;
    lapilli::OrderedMap<std::string, std::size_t> distance;
    lapilli::OrderedMap<std::string, std::string> via;
    std::optional<std::string> owner;
    std::optional<std::string> program_domain;
    std::vector<EntryPointFrontier> frontier;
};

// Graph edge and the roots whose traversal trees use it.
struct EntryPointEdge {
    std::string from;
    std::string to;
    EdgeKind kind = EdgeKind::Calls;
    std::vector<std::string> on_tree_of;
};

// Symbol left outside every entry traversal.
struct UnrootedSymbol {
    std::string anchor;
    std::string name;
    std::string path;
};

// Versioned reachability snapshot keyed by project and source revision.
struct EntryPointGraph {
    static constexpr int kSchemaVersion = 1;
    std::string project_id;
    std::string source_revision;
    std::string definition_fingerprint;
    std::vector<EntryPointSummary> entries;
    std::vector<EntryPointNode> nodes;
    std::vector<EntryPointEdge> edges;
    std::vector<UnrootedSymbol> unrooted;
    std::vector<EntryPointDiagnostic> diagnostics;
};

// Anchor lookups for business ownership and program domain.
struct EntryPointColoring {
    lapilli::OrderedMap<AnchorId, std::string> owner;
    lapilli::OrderedMap<AnchorId, std::string> program_domain;
};

} // namespace anatomia::entrypoints
