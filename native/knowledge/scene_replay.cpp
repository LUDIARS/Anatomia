#include "scene_replay.hpp"
#include "../dag/hash.hpp"
#include <set>

namespace anatomia::knowledge {
namespace {
using std::string;
using std::string_view;

void require(bool ok, ReplayError error = ReplayError::unsupported) {
    if (!ok) throw error;
}

string hex(string_view bytes) {
    auto result = dag::sha256_hex(bytes);
    require(result.has_value(), ReplayError::digest_failed);
    return *result;
}

string hash(string_view bytes) { return "sha256:" + hex(bytes); }

// Recognize exactly the canonical field order and value domains of the
// supported writer subset. Never skip unknown keys, operations or suffixes.
struct Cursor {
    string_view rest;
    void take(string_view token) {
        require(rest.starts_with(token));
        rest.remove_prefix(token.size());
    }
    string_view before(string_view delimiter) {
        const auto n = rest.find(delimiter);
        require(n != string_view::npos);
        const auto part = rest.substr(0, n);
        rest.remove_prefix(n);
        return part;
    }
};

struct Page {
    string id, label, scene, transition;
};

Page page(Cursor& c, const Generation& g) {
    c.take(R"({"aliases":[],"data":)");
    const string prefix = R"({"activeDomainIds":[],"aliases":[],"containedSceneIds":[],)";
    c.take(prefix);
    c.take(R"("derivedOwner":"scene-definition:demo",)");
    const auto start = c.rest;
    c.take(R"("elements":[],"entryCodeSymbolIds":[],"id":")");
    Page p;
    p.id = c.before("\"");
    c.take(R"(","identityBasis":"route-id","kind":"page","label":")");
    p.label = c.before("\"");
    require(p.label.size() >= 2 && p.label.size() <= 33 && p.label.front() == '/' &&
            p.label.find_first_not_of("abcdefghijklmnopqrstuvwxyz", 1) == string::npos);
    const auto id = "scene:demo/route-id-" + p.label.substr(1) + "-" + hex("route-id:" + p.label).substr(0,12);
    require(p.id == id, ReplayError::inconsistent_graph);
    c.take(R"(","nativeIdentity":")" + p.label +
           R"(","origin":"route","reachedCodeSymbolIds":[],"referenceKeys":[")" + p.label +
           R"("],"relatedSpecClauseIds":[],"sourceAnchor":{"detector":"test","endLine":1,"path":"ui/page.ts","reason":"route","startLine":1},"sourceRevision":")" +
           g.source_revision + R"(","tombstone":false,"transitionSceneIds":[)");
    if (c.rest.starts_with('"')) {
        c.take("\"");
        p.transition = c.before("\"");
        require(!p.transition.empty());
        c.take("\"");
    }
    c.take("]}");
    // The writer fingerprints data before adding derivedOwner.
    p.scene = prefix + string(start.substr(0, start.size() - c.rest.size()));
    c.take(R"(,"id":")" + id + R"(","kind":"scene","revision":{"contentFingerprint":")" +
           hash(p.scene) + R"(","sourcePath":"ui/page.ts","sourceRevision":")" + g.source_revision + R"("}})");
    return p;
}

string edge(const std::vector<Page>& pages) {
    if (pages.empty()) return {};
    require(pages.back().transition.empty(), ReplayError::inconsistent_graph);
    if (pages.size() == 1) return {};
    const auto& a = pages.front();
    const auto& b = pages.back();
    require(a.label < b.label && a.transition == b.id, ReplayError::inconsistent_graph);
    return R"({"evidence":{"derivedOwner":"scene-definition:demo"},"from":")" + a.id +
           R"(","id":"scene-transitions-to:)" + a.id + "->" + b.id +
           R"(","kind":"scene-transitions-to","to":")" + b.id + R"("})";
}

string markdown(const Page& p, const Generation& g) {
    return "---\ntype: data\ntitle: \"" + p.label + "\"\nservice: \"demo\"\nstatus: implemented\n"
           "x-anatomia:\n  kind: scene\n  id: \"" + p.id + "\"\n  generated: true\n"
           "  source-revision: \"" + g.source_revision + "\"\n  source-fingerprint: \"" +
           g.definition_fingerprint + "\"\n  generator-schema: 1\n---\n\n# " + p.label +
           "\n\nDefinition origin: route; identity: route-id.\nSource: ui/page.ts:1 (route)\n\n"
           "## Entry CodeSymbols\n\n- (none)\n\n## Reached CodeSymbols (non-entry)\n\n- (none)\n\n"
           "## Elements\n\n- (none)\n\n## Transitions\n\n- " +
           (p.transition.empty() ? "(none)" : p.transition) +
           "\n\n## Active Domains\n\n- (none)\n\n## Related SpecClauses\n\n- (none)\n\n"
           "Complete relations: `../scene-edges.jsonl`.\n";
}

Reference project(const Generation& g, const std::vector<Page>& pages, const string& relation) {
    Reference ref{g,true,{},{}};
    string scenes;
    for (const auto& p : pages) {
        if (!scenes.empty()) scenes += ',';
        scenes += p.scene;
        ref.scene_ids.push_back(p.id);
    }
    const auto manifest = R"({"definitionFingerprint":")" + g.definition_fingerprint +
        R"(","knowledgeHead":")" + g.head + R"(","projectId":"demo","projectionSchema":1,"scenes":[)" +
        scenes + R"(],"schemaVersion":1,"sourceRevision":")" + g.source_revision + "\"}\n";
    ref.entries.push_back({"scene-edges.jsonl","scene-edges:demo",hash(relation.empty() ? "" : relation+"\n")});
    ref.entries.push_back({"scene-manifest.json","scene-manifest:demo",hash(manifest)});
    for (const auto& p : pages) {
        auto path = "scenes/" + p.id.substr(p.id.find('/')+1) + "-" + hex(p.id).substr(0,10) + ".md";
        ref.entries.push_back({path,p.id,hash(markdown(p,g))});
    }
    return ref;
}

void digest(string_view value) {
    require(value.size() == 71 && value.starts_with("sha256:") &&
            value.find_first_not_of("0123456789abcdef",7) == string_view::npos,
            ReplayError::invalid_digest);
}

struct Replacement {
    string head, fingerprint, relation;
    std::vector<Page> pages;
};

Replacement transaction(string_view bytes, const Generation& g, const string& previous,
                        std::set<string>& seen) {
    Cursor c{bytes};
    c.take(R"({"analysisSnapshotId":"scene:)");
    const string fingerprint(c.before("\""));
    digest(fingerprint);
    c.take(R"(","operations":[{"edges":[)");
    const auto edges = c.before(R"(],"nodes":[)");
    c.take(R"(],"nodes":[)");
    std::vector<Page> pages;
    if (!c.rest.starts_with(']')) {
        pages.push_back(page(c,g));
        if (c.rest.starts_with(',')) {
            c.take(",");
            pages.push_back(page(c,g));
        }
    }
    const auto relation = edge(pages);
    require(edges == relation, ReplayError::inconsistent_graph);
    c.take(R"(],"op":"replace-derived-set","owner":"scene-definition:demo"}],"origin":"code-sync","previousHead":)" + previous + ","
           R"("provenance":{"approval":{"kind":"automatic","reviewRef":null},"generatorSchema":1,"proposalIds":[]},)"
           R"("schemaVersion":1,"sourceRevisions":{"code":")" + g.source_revision + R"(","spec":null,"trace":null})");
    const string payload_start(bytes.substr(0, bytes.size()-c.rest.size()));
    c.take(R"(,"transactionHash":")");
    const string head(c.before("\""));
    digest(head);
    c.take("\"");
    const string suffix(c.rest);
    c.take(R"(,"transactionId":"tx:scene-sync/)");
    const string id(c.before("\""));
    require(c.rest == "\"}" && seen.insert(id).second);
    const auto tx = hex(R"({"fingerprint":")" + fingerprint + R"(","head":)" + previous + "}").substr(0,24);
    require(id == tx);
    require(hash(payload_start + suffix) == head, ReplayError::invalid_digest);
    return {head, fingerprint, relation, std::move(pages)};
}
}

std::expected<Reference, ReplayError> replay_scene_log(string_view bytes, const Generation& g) try {
    require(g.project == "demo" && g.schema == 1 && g.generator == 1 && g.projection == 1);
    digest(g.head);
    digest(g.source_revision);
    digest(g.definition_fingerprint);
    constexpr std::size_t line_limit = 8192, transaction_limit = 256;
    require(bytes.size() <= line_limit * transaction_limit && bytes.ends_with('\n'));
    std::set<string> seen;
    Replacement current;
    while (!bytes.empty()) {
        const auto n = bytes.substr(0,line_limit).find('\n');
        require(n != string_view::npos && n != 0 && seen.size() < transaction_limit);
        const string previous = seen.empty() ? "null" : "\"" + current.head + "\"";
        // One owner and a full replacement per transaction. No old edges survive.
        current = transaction(bytes.substr(0,n),g,previous,seen);
        bytes.remove_prefix(n+1);
    }
    require(current.head == g.head && current.fingerprint == g.definition_fingerprint,
            ReplayError::invalid_digest);
    return project(g,current.pages,current.relation);
} catch (ReplayError error) {
    return std::unexpected(error);
}
}
