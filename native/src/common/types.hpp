// Domain: platform-foundation
#pragma once

#include <lapilli/json.hpp>
#include <lapilli/ordered.hpp>

#include <compare>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// The shared data contracts in src/types.ts. Field names use snake_case internally.
// UTF-8 text, with all syntax indices and columns measured in UTF-16 code units.
namespace anatomia {

using lapilli::Json;

// T | null is optional<T>. An optional field that can ALSO contain null needs three states.
template <class T>
using OptionalNullable = std::variant<std::monostate, std::nullptr_t, T>;

struct AnchorId {
    std::string value;
    auto operator<=>(const AnchorId&) const = default;
};

struct AstPoint {
    std::size_t row = 0;
    std::size_t column = 0;
};

// The tree owns the nodes. Parent, children, named children and field lookups must all
// point into the same storage so equality by identity survives freezing. FunctionNode
// keeps that storage alive through an aliasing shared_ptr to its body.
struct AstNode {
    using Children = std::vector<const AstNode*>;

    std::string type;
    std::string text;
    std::size_t start_index = 0;
    AstPoint start_position;
    AstPoint end_position;
    bool is_named = false;
    bool is_extra = false;
    const AstNode* parent = nullptr;
    Children children;
    Children named_children;
    lapilli::OrderedMap<std::string, Children> fields;

    [[nodiscard]] std::size_t child_count() const noexcept { return children.size(); }

    [[nodiscard]] const AstNode* child(std::size_t index) const noexcept {
        return index < children.size() ? children[index] : nullptr;
    }

    [[nodiscard]] std::span<const AstNode* const> children_for_field_name(
        const std::string& field_name) const {
        if (const auto* nodes = fields.get(field_name)) return *nodes;
        return {};
    }

    [[nodiscard]] const AstNode* child_for_field_name(const std::string& field_name) const {
        const auto nodes = children_for_field_name(field_name);
        return nodes.empty() ? nullptr : nodes.front();
    }

    // Preorder, including this node, as in src/dag/freeze.ts. Avoid recursion on deep trees.
    [[nodiscard]] Children descendants_of_type(std::string_view wanted) const {
        Children result;
        Children pending{this};
        while (!pending.empty()) {
            const auto* node = pending.back();
            pending.pop_back();
            if (node->type == wanted) result.push_back(node);
            for (auto it = node->children.rbegin(); it != node->children.rend(); ++it) {
                if (*it != nullptr) pending.push_back(*it);
            }
        }
        return result;
    }
};

enum class Lang { Cpp, CSharp, TypeScript, Tsx };

struct SourcePosition {
    std::size_t line = 0;
    std::size_t column = 0;
};

struct SourceRange {
    SourcePosition start;
    SourcePosition end;
    std::string file_path;
};

struct ParamInfo {
    std::string name{};
    std::optional<std::string> type{};
    OptionalNullable<std::string> element_type{};
};

struct CallSite {
    std::string name;
    // null is unqualified. An empty chain denotes a receiver with no known type.
    std::optional<std::vector<std::string>> receiver;
};

struct CallLocal {
    std::string name;
    std::optional<std::vector<std::string>> receiver;
    std::string method;
};

struct RangeFor {
    struct ContainerCall {
        std::optional<std::vector<std::string>> receiver;
        std::string method;
    };

    std::string loop_var;
    std::optional<std::string> explicit_type;
    std::optional<std::string> container;
    std::optional<ContainerCall> container_call;
};

struct FunctionEdgeInfo {
    AnchorId anchor_id{};
    std::vector<CallSite> calls{};
    std::vector<std::string> read_field_names{};
    std::vector<std::string> write_field_names{};
    lapilli::OrderedMap<std::string, std::string> symbol_types{};
    lapilli::OrderedMap<std::string, std::string> container_elem{};
    std::vector<CallLocal> call_locals{};
    std::vector<RangeFor> range_fors{};
    std::optional<std::string> self_type{};
    std::optional<std::vector<CallSite>> property_reads{};
};

struct FunctionNode {
    enum class Accessor { Get, Set };
    using TemplateMatches = lapilli::OrderedMap<std::string, std::optional<std::string>>;

    std::optional<AnchorId> id;
    std::optional<std::string> structural_hash;
    std::optional<std::string> signature_shape;
    std::optional<std::vector<std::string>> lexical_context;
    std::string name;
    std::string signature;
    std::optional<std::string> enclosing_type;
    std::optional<std::vector<ParamInfo>> params;
    OptionalNullable<std::string> return_type;
    OptionalNullable<std::string> return_element_type;
    std::optional<Accessor> accessor;
    SourceRange source_range;
    std::shared_ptr<const AstNode> body_ast; // in-memory only, never serialized
    OptionalNullable<FunctionEdgeInfo> edge_info;
    std::optional<TemplateMatches> template_matches;
};

struct FieldInfo {
    std::string name{};
    std::optional<std::string> type{};
    OptionalNullable<std::string> element_type{};
    std::optional<std::string> init_call{};
};

struct TypeDecl {
    std::string name;
    std::vector<std::string> bases;
    std::optional<std::vector<FieldInfo>> fields;
    std::string file_path;
    std::optional<SourceRange> source_range;
};

enum class ReferenceKind { Call, Constructor, CallbackReference };

struct SourceReferenceSyntax {
    struct Scope {
        std::optional<std::size_t> parent;
        std::optional<bool> uncertain;
    };
    struct Import {
        std::string source;
        std::string name;
    };
    struct Binding {
        std::size_t scope = 0;
        std::string name;
        std::vector<AnchorId> targets;
        std::optional<Import> imported;
    };
    struct Export {
        std::string name;
        std::string binding;
    };
    struct Reference {
        std::size_t scope = 0;
        std::string name;
        ReferenceKind kind = ReferenceKind::Call;
        std::size_t line = 0;
        std::size_t column = 0;
        std::optional<AnchorId> owner;
    };

    static constexpr int kVersion = 2;
    std::vector<Scope> scopes;
    std::vector<Binding> bindings;
    std::vector<Export> exports;
    std::vector<Reference> references;
};

struct SourceReferenceEvidence {
    AnchorId target;
    ReferenceKind kind = ReferenceKind::Call;
    std::string file;
    std::size_t line = 0;
    std::size_t column = 0;
    std::optional<AnchorId> owner;
};

struct FileNode {
    std::optional<SourceReferenceSyntax> reference_syntax;
    std::string path;
    std::optional<std::string> hash;
    std::optional<std::string> content_hash;
    std::vector<FunctionNode> functions;
    std::optional<std::vector<TypeDecl>> types;
    std::optional<std::vector<std::string>> template_keys;
};

enum class EdgeKind { Calls, Depends, Reads, Writes, Implements, Overrides, Includes };
enum class NodeKind { Function, Method, Class, Module, File };

struct CodeNode {
    AnchorId id;
    std::string name;
    std::optional<std::string> signature_shape;
    NodeKind kind = NodeKind::Function;
    SourceRange source_range;
    std::optional<std::vector<std::string>> tags;
};

struct Edge {
    AnchorId from;
    AnchorId to;
    EdgeKind kind = EdgeKind::Calls;
};

enum class UnresolvedReason {
    AbstractNoImpl,
    ExternalType,
    UnresolvedReceiver,
    NoLocalCandidate,
};

struct UnresolvedCall {
    AnchorId from;
    std::string callee_name;
    std::optional<std::string> receiver_type;
    UnresolvedReason reason = UnresolvedReason::NoLocalCandidate;
};

enum class RuleSeverity { Block, Warn };
enum class RuleScope { Global, Domain };
enum class ViolationSeverity { Error, Warning, Info };

struct NodeFilter {
    std::optional<NodeKind> kind;
    std::optional<std::string> name_pattern;
    std::optional<std::string> signature_shape_pattern;
    std::optional<std::string> path_pattern;
    std::optional<std::vector<std::string>> tags;
};

// Model the TS discriminated union so a predicate only carries its own fields.
struct Predicate {
    struct EdgeForbidden {
        NodeFilter from;
        NodeFilter to;
        EdgeKind kind = EdgeKind::Calls;
    };
    struct FanInCap {
        NodeFilter target;
        double max = 0;
        std::optional<EdgeKind> kind;
    };
    struct FanOutCap {
        NodeFilter target;
        double max = 0;
        std::optional<EdgeKind> kind;
    };
    struct NoCycle {
        NodeFilter scope;
        std::optional<EdgeKind> kind;
    };
    struct TemplatePredicate {
        std::string template_id;
    };
    struct And {
        std::vector<Predicate> children;
    };
    struct Or {
        std::vector<Predicate> children;
    };
    struct Not {
        explicit Not(Predicate predicate);
        std::shared_ptr<const Predicate> child;
    };

    std::variant<EdgeForbidden, FanInCap, FanOutCap, NoCycle, TemplatePredicate, And, Or, Not>
        value{EdgeForbidden{}};
};

inline Predicate::Not::Not(Predicate predicate)
    : child(std::make_shared<const Predicate>(std::move(predicate))) {}

struct Rule {
    std::string id;
    RuleScope scope = RuleScope::Global;
    std::string description;
    Predicate predicate;
    RuleSeverity severity = RuleSeverity::Block;
};

struct Violation {
    std::string rule_id;
    std::vector<AnchorId> anchors;
    std::string evidence;
    ViolationSeverity severity = ViolationSeverity::Error;
};

enum class LinkEvidence { Explicit, Structural, Semantic };

struct SpecClause {
    enum class UnitKind { Heading, Paragraph, ListItem, TableRow, Definition, CodeReference };
    enum class Modality { Must, MustNot, Should, May, Descriptive };
    struct SourceLines {
        std::size_t start = 0;
        std::size_t end = 0;
    };
    struct Provenance {
        static constexpr std::string_view kMethod = "markdown-ast";
        std::string source_revision;
    };

    std::string id;
    std::optional<std::string> document_id;
    std::optional<bool> explicit_id;
    std::string source_file;
    std::string heading;
    std::string text;
    std::optional<UnitKind> unit_kind;
    std::optional<std::string> structural_address;
    std::optional<SourceLines> source_lines;
    std::optional<std::string> revision_hash;
    std::optional<Modality> modality;
    std::optional<std::vector<std::string>> domain_refs;
    std::optional<std::vector<std::string>> symbol_refs;
    std::optional<std::vector<std::string>> code_references;
    std::optional<Provenance> provenance;
    std::optional<std::vector<double>> embedding;
};

struct Link {
    AnchorId from;
    std::string to;
    double confidence = 0;
    LinkEvidence evidence = LinkEvidence::Explicit;
    std::optional<bool> ratified;
};

struct NearestEntry {
    std::string entry_id;
    std::vector<std::string> classes;
    std::string name;
    std::string path;
    std::size_t distance = 0;
};

struct ContextBundle {
    std::optional<AnchorId> landing_anchor;
    std::vector<Rule> applicable_rules;
    std::vector<SpecClause> spec_clauses;
    std::vector<FunctionNode> exemplars;
    std::vector<AnchorId> impact_radius;
    std::vector<std::string> existing_domains;
    std::vector<NearestEntry> nearest_entries;
};

struct GateResult {
    enum class Gate {
        RuleConformance,
        Duplication,
        SpecLinkage,
        CouplingDelta,
        ConventionDrift,
        PlanConformance,
    };
    Gate gate = Gate::RuleConformance;
    bool pass = false;
    std::vector<AnchorId> anchors;
    std::optional<std::string> suggestion;
};

struct Verdict {
    bool pass = false;
    std::vector<GateResult> gates;
    std::vector<AnchorId> anchors;
    std::optional<std::string> suggestion;
};

} // namespace anatomia
