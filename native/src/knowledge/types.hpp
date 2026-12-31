#pragma once

#include "common/types.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace anatomia::knowledge {

enum class KnowledgeNodeKind {
    Domain,
    SpecDocument,
    SpecClause,
    CodeSymbol,
    ProgramDomain,
    Scene,
    SceneElement,
    EntryPoint,
    RefactoringProposal
};

enum class KnowledgeEdgeKind {
    SubdomainOf,
    DomainRelatesDomain,
    DomainOwnsSpec,
    DomainRelatesSpec,
    DomainOwnsCode,
    ProgramDomainContainsCode,
    DomainUsesCode,
    CodeRelatesSpec,
    SceneContains,
    SubsceneOf,
    SceneTransitionsTo,
    SceneHasEntry,
    SceneActivatesCode,
    SceneActivatesDomain,
    SceneRelatesSpec,
    SceneElementRealizedBy,
    EntryPointHasSymbol,
    EntryPointActivatesDomain
};

// Represent the source line interval used as revision evidence.
struct SourceLines {
    std::size_t start_line = 0;
    std::size_t end_line = 0;
};

// Bind a source revision and content fingerprint to an optional location.
struct RevisionEvidence {
    std::string source_revision;
    std::string content_fingerprint;
    std::optional<std::string> source_path;
    std::optional<SourceLines> source_range;
};

// An identified entity with revision evidence and kind-specific JSON data.
struct KnowledgeNode {
    std::string id;
    KnowledgeNodeKind kind{};
    std::optional<std::vector<std::string>> aliases;
    RevisionEvidence revision;
    std::optional<Json> data;
};

// A typed link between entities with optional supporting evidence.
struct KnowledgeEdge {
    std::string id;
    KnowledgeEdgeKind kind{};
    std::string from;
    std::string to;
    std::optional<Json> evidence;
};

// Insert or replace the node with the same ID in a transaction.
struct UpsertNode {
    KnowledgeNode record;
};

// Insert or replace the edge with the same ID in a transaction.
struct UpsertEdge {
    KnowledgeEdge record;
};

// Select a node for removal by its current graph identity.
struct RemoveNode {
    std::string id;
};

// Select an edge for removal by its current graph identity.
struct RemoveEdge {
    std::string id;
};

// Replace all derived records belonging to a single owner in one operation.
struct ReplaceDerivedSet {
    std::string owner;
    std::vector<KnowledgeNode> nodes;
    std::vector<KnowledgeEdge> edges;
};
using KnowledgeOperation =
    std::variant<UpsertNode, UpsertEdge, RemoveNode, RemoveEdge, ReplaceDerivedSet>;

// Group proposed changes with their source revisions and approval provenance.
struct KnowledgeTransactionDraft {
    enum class Origin { HumanApproval, CodeSync, Migration };
    struct Approval {
        enum class Kind { Human, Agent, Automatic, Migration };
        Kind kind{};
        // An approval that never named a reference omits the key instead of storing null.
        OptionalNullable<std::string> review_ref = nullptr;
    };
    struct Provenance {
        std::vector<std::string> proposal_ids;
        Approval approval;
        double generator_schema = 1;
    };
    std::string transaction_id;
    std::string analysis_snapshot_id;
    Json source_revisions;
    Origin origin{};
    std::vector<KnowledgeOperation> operations;
    Provenance provenance;
    // Operations that arrived as JSON are hashed and stored as received. Replay validates them.
    std::optional<Json> received_operations = std::nullopt;
};

// Bind a draft to the preceding log head and its own integrity hash.
struct KnowledgeTransaction : KnowledgeTransactionDraft {
    static constexpr int kSchemaVersion = 1;
    std::optional<std::string> previous_head;
    std::string transaction_hash;
};

// A null head means an empty log. Replay preserves insertion order even when replacing records.
struct KnowledgeGraph {
    std::optional<std::string> head;
    std::vector<KnowledgeTransaction> transactions;
    lapilli::OrderedMap<std::string, KnowledgeNode> nodes;
    lapilli::OrderedMap<std::string, KnowledgeEdge> edges;
};

// x-anatomia.kind is an open namespace, including user-defined OKF profiles.
using OkfRoutingKind = std::string;

// Preserve raw OKF metadata alongside normalized routing and identity fields.
struct OkfProfile {
    enum class Type { Data, Feature, Interface, Plan, Setup, Test };
    struct Extension {
        OkfRoutingKind kind;
        std::optional<std::string> id;
        bool generated = false;
        std::vector<std::string> domain_refs;
        std::vector<std::string> symbol_refs;
    };
    std::optional<Type> type;
    std::optional<std::string> title;
    std::optional<std::string> service;
    std::optional<std::string> domain;
    std::optional<std::string> status;
    Extension anatomia;
    Json raw;
};

// Return routing, identity and source-bound clauses from a single document.
struct ParsedOkfDocument {
    enum class Route { AuthoredSpec, Domain, Scene, SceneAnnotation, Generated };
    Route route{};
    std::string document_id;
    bool explicit_document_id = false;
    OkfProfile profile;
    std::string source_revision;
    std::string source_file;
    std::vector<SpecClause> clauses;
};

// Pair the destination and owning entity with text or binary output.
struct GeneratedArtifact {
    std::string path;
    std::variant<std::string, std::vector<std::byte>> content;
    std::string entity_id;
};

// Track the last generated content hash for a path and its owner.
struct GeneratedManifestEntry {
    std::string path;
    std::string content_hash;
    std::string entity_id;
};

// Record input and output fingerprints and all managed files for one generation.
struct GeneratedManifest {
    static constexpr int kSchemaVersion = 1;
    double generator_schema = 1;
    double projection_schema = 1;
    std::optional<std::string> knowledge_head;
    std::string source_revision;
    std::string source_fingerprint;
    std::string output_fingerprint;
    std::vector<GeneratedManifestEntry> files;
};

} // namespace anatomia::knowledge
