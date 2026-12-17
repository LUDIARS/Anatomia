#include "scene_replay.hpp"
#include "../dag/hash.hpp"
#include <set>
#include <map>
#include <algorithm>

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

struct DirectEntry { string id,path; unsigned start; };

struct Page {
    string id, label, scene, transition;
    std::vector<DirectEntry> entries;
    unsigned source_line=1;
};

// Decode only the BMP forms used below. Overlong and surrogate encodings
// cannot enter the supported identifier repertoire.
unsigned next_unit(string_view& text) {
    const unsigned char lead=text.front();
    text.remove_prefix(1);
    if (lead<128) return lead;
    require(lead>=0xc2 && lead<=0xef);
    const int count=lead<0xe0 ? 1 : 2;
    unsigned value=lead & (count==1 ? 31 : 15);
    for (int i=0;i<count;++i) {
        require(!text.empty() && (text.front()&0xc0)==0x80);
        value=value*64+(text.front()&63);
        text.remove_prefix(1);
    }
    require(count==1 || value>=0x800);
    return value;
}

// Restricted durableNativeKey. NFKC affects the readable part alone.
// Preserve the raw graph spelling for the digest and the canonical node.
string symbol_id(const string& name,const string& path) {
    require(path=="ui/page.ts" || path=="ui/panel.ts" || path=="ui/actions.ts");
    require(!name.empty() && name.size()<=96);
    string_view text=name;
    string readable;
    bool start=true, separator=false, qualified=false;
    unsigned length=0;
    while (!text.empty()) {
        unsigned c=next_unit(text);
        if (c=='.' || c==':') {
            require(!qualified && !start);
            qualified=start=true;
            if (c==':') {
                require(text.starts_with(':'));
                text.remove_prefix(1);
                separator=true;
            } else if (!readable.empty()) {
                if (separator) readable+='-';
                readable+='.';
                separator=false;
            }
            continue;
        }
        require(++length<=32);
        if ((c>=0xff21 && c<=0xff3a) || (c>=0xff41 && c<=0xff5a)) c-=0xfee0;
        if (c>='A' && c<='Z') c+='a'-'A';
        if (c=='e' && text.starts_with("\xcc\x81")) {
            text.remove_prefix(2);
            c=0xe9;
        }
        if ((c>=0x4e00 && c<=0x9fff) || c==0xe9 || c==0xc9) {
            separator=true;
        } else {
            require((c>='a' && c<='z') || (!start && (c=='_' || (c>='0' && c<='9'))));
            if (separator && !readable.empty()) readable+='-';
            if (!readable.empty() || c!='_') readable+=static_cast<char>(c);
            separator=false;
        }
        start=false;
    }
    require(!start);
    if (!readable.empty()) readable+='-';
    readable+="ui-"+path.substr(3);
    if (readable.size()>48) readable.resize(48);
    return "code:demo/typescript-" + hex("typescript").substr(0,12) + "/" +
           readable + "-" + hex(name + "\n" + path).substr(0,12);
}

// Only the variable ASCII suffix of an ID differs here. Node uses localeCompare
// for records and edges, ordinal sort for the scene's arrays and Markdown.
bool record_less(string_view a,string_view b) {
    constexpr string_view order="_-./0123456789abcdefghijklmnopqrstuvwxyz";
    return std::lexicographical_compare(a.begin(),a.end(),b.begin(),b.end(),
        [order](char x,char y){return order.find(x)<order.find(y);});
}

void code_node(Cursor& c,const string& id,const CodeEvidence::Input& item,const string& revision) {
    const auto& [name,anchor,path,start,end]=item;
    c.take(R"({"data":{"derivedOwner":"scene-definition:demo","language":"typescript","qualifiedName":")" +
           name + R"(","signature":")" + name + R"(","signatureShape":")" + name +
           R"("},"id":")" + id + R"(","kind":"code-symbol","revision":{"contentFingerprint":"anchor:)" +
           anchor + R"(","sourcePath":")" + path + R"(","sourceRange":{"endLine":)" + std::to_string(end) +
           R"(,"startLine":)" + std::to_string(start) + R"(},"sourceRevision":")" +
           revision + R"("}},)");
}

// reachFrom inserts unique anchors in ascending order. derive keeps the last
// node per symbol ID after stable sorting. Equal names in one file retain the
// greatest anchor, independently of input order, in this direct-only subset.
std::vector<DirectEntry> direct_entries(Cursor& c, const CodeEvidence& code, const string& revision) {
    require(code.source_revision==revision && code.additional.size()<=2);
    std::map<string,CodeEvidence::Input,decltype(&record_less)> unique(record_less);
    std::map<string,string> anchors;
    auto add=[&](const CodeEvidence::Input& item) {
        const auto& [name,anchor,path,start,end]=item;
        require(start<=end && end<65536);
        require(anchor.size()==16 && anchor.find_first_not_of("0123456789abcdef")==string::npos);
        const auto id=symbol_id(name,path);
        const auto [old,fresh]=anchors.emplace(anchor,id);
        require(fresh || old->second==id);
        const auto [it,added]=unique.emplace(id,item);
        if (!added) {
            require(it->second.name==name && it->second.path==path);
            require(code.complete_direct_set || it->second.anchor==anchor);
            if (it->second.anchor==anchor) require(it->second==item);
            else if (it->second.anchor<anchor) it->second=item;
        }
    };
    add({code.name,code.anchor,code.path,code.start,code.end});
    for (const auto& item:code.additional) add(item);
    std::vector<DirectEntry> ids;
    for (const auto& [id,item]:unique) {
        code_node(c,id,item,revision);
        ids.push_back({id,item.path,item.start});
    }
    std::ranges::sort(ids,{},&DirectEntry::id);
    return ids;
}

Page page(Cursor& c, const string& revision, const std::vector<DirectEntry>& entries,
          unsigned first=1,unsigned last=1) {
    require(first>0 && first<=last && last<=65536);
    c.take(R"({"aliases":[],"data":)");
    const string prefix = R"({"activeDomainIds":[],"aliases":[],"containedSceneIds":[],)";
    c.take(prefix);
    c.take(R"("derivedOwner":"scene-definition:demo",)");
    const auto start = c.rest;
    string item;
    for (const auto& entry:entries) {
        if (!item.empty()) item+=',';
        item+='"'+entry.id+'"';
    }
    c.take(R"("elements":[],"entryCodeSymbolIds":[)" + item + R"(],"id":")");
    Page p;
    p.entries = entries;
    p.source_line=first;
    p.id = c.before("\"");
    c.take(R"(","identityBasis":"route-id","kind":"page","label":")");
    p.label = c.before("\"");
    require(p.label.size() >= 2 && p.label.size() <= 33 && p.label.front() == '/' &&
            p.label.find_first_not_of("abcdefghijklmnopqrstuvwxyz", 1) == string::npos);
    const auto id = "scene:demo/route-id-" + p.label.substr(1) + "-" + hex("route-id:" + p.label).substr(0,12);
    require(p.id == id, ReplayError::inconsistent_graph);
    c.take(R"(","nativeIdentity":")" + p.label +
           R"(","origin":"route","reachedCodeSymbolIds":[)" + item + R"(],"referenceKeys":[")" + p.label +
           R"("],"relatedSpecClauseIds":[],"sourceAnchor":{"detector":"test","endLine":)" + std::to_string(last) +
           R"(,"path":"ui/page.ts","reason":"route","startLine":)" + std::to_string(first) + R"(},"sourceRevision":")" +
           revision + R"(","tombstone":false,"transitionSceneIds":[)");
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
           hash(p.scene) + R"(","sourcePath":"ui/page.ts","sourceRevision":")" + revision + R"("}})");
    return p;
}

string membership(const Page& p, const string& separator) {
    string result;
    auto records=p.entries;
    std::ranges::sort(records,record_less,&DirectEntry::id);
    auto links = [&](const string& kind) {
        for (const auto& [id,path,start]:records) {
            const string evidence=kind=="scene-activates-code" ?
                R"(,"reachability":"direct","sourceAnchor":")" + path + ":" + std::to_string(start) + R"(")" : "";
            if (!result.empty()) result+=separator;
            result+=R"({"evidence":{"derivedOwner":"scene-definition:demo")" + evidence +
                    R"(},"from":")" + p.id + R"(","id":")" + kind + ":" + p.id + "->" + id +
                    R"(","kind":")" + kind + R"(","to":")" + id + R"("})";
        }
    };
    links("scene-activates-code");
    links("scene-has-entry");
    return result;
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
    string list;
    for (const auto& entry:p.entries) {
        if (!list.empty()) list+="\n- ";
        list+=entry.id;
    }
    return "---\ntype: data\ntitle: \"" + p.label + "\"\nservice: \"demo\"\nstatus: implemented\n"
           "x-anatomia:\n  kind: scene\n  id: \"" + p.id + "\"\n  generated: true\n"
           "  source-revision: \"" + g.source_revision + "\"\n  source-fingerprint: \"" +
           g.definition_fingerprint + "\"\n  generator-schema: 1\n---\n\n# " + p.label +
           "\n\nDefinition origin: route; identity: route-id.\nSource: ui/page.ts:" + std::to_string(p.source_line) + " (route)\n\n"
           "## Entry CodeSymbols\n\n- " + (list.empty() ? "(none)" : list) + "\n\n## Reached CodeSymbols (non-entry)\n\n- (none)\n\n"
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
    string head, fingerprint, relation, revision;
    std::vector<Page> pages;
};

Replacement transaction(string_view bytes, const CodeEvidence* code, const string& previous,
                        std::set<string>& seen) {
    // Read ahead to validate every node against this line, then consume
    // the same field in canonical order when checking the entire envelope.
    constexpr string_view key = R"("sourceRevisions":{"code":")";
    const auto pos = bytes.rfind(key);
    require(pos != string_view::npos);
    const string revision(bytes.substr(pos+key.size(),71));
    digest(revision);
    Cursor c{bytes};
    c.take(R"({"analysisSnapshotId":"scene:)");
    const string fingerprint(c.before("\""));
    digest(fingerprint);
    c.take(R"(","operations":[{"edges":[)");
    const auto edges = c.before(R"(],"nodes":[)");
    c.take(R"(],"nodes":[)");
    std::vector<Page> pages;
    if (code) {
        const auto entries = direct_entries(c,*code,revision);
        pages.push_back(page(c,revision,entries,code->scene_start,code->scene_end));
    } else if (!c.rest.starts_with(']')) {
        pages.push_back(page(c,revision,{}));
        if (c.rest.starts_with(',')) {
            c.take(",");
            pages.push_back(page(c,revision,{}));
        }
    }
    auto relation = edge(pages);
    if (code) {
        require(edges == membership(pages.front(),","), ReplayError::inconsistent_graph);
        relation = membership(pages.front(),"\n");
    } else require(edges == relation, ReplayError::inconsistent_graph);
    c.take(R"(],"op":"replace-derived-set","owner":"scene-definition:demo"}],"origin":"code-sync","previousHead":)" + previous + ","
           R"("provenance":{"approval":{"kind":"automatic","reviewRef":null},"generatorSchema":1,"proposalIds":[]},)"
           R"("schemaVersion":1,"sourceRevisions":{"code":")" + revision + R"(","spec":null,"trace":null})");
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
    return {head, fingerprint, relation, revision, std::move(pages)};
}

Replacement replay_chain(string_view bytes, std::span<const CodeEvidence> evidence) {
    constexpr std::size_t line_limit = 8192, transaction_limit = 256;
    require(bytes.size() <= line_limit * transaction_limit && bytes.ends_with('\n'));
    std::set<string> seen;
    Replacement current;
    while (!bytes.empty()) {
        const auto n = bytes.substr(0,line_limit).find('\n');
        require(n != string_view::npos && n != 0 && seen.size() < transaction_limit);
        const string previous = seen.empty() ? "null" : "\"" + current.head + "\"";
        // One owner and a full replacement per transaction. No old edges survive.
        require(evidence.empty() || seen.size() < evidence.size());
        const auto* code = evidence.empty() ? nullptr : &evidence[seen.size()];
        current = transaction(bytes.substr(0,n),code,previous,seen);
        bytes.remove_prefix(n+1);
    }
    require(evidence.empty() || seen.size() == evidence.size());
    return current;
}
}

std::expected<Reference, ReplayError> replay_scene_log(string_view bytes, const Generation& g,
                                                       std::span<const CodeEvidence> evidence) try {
    require(g.project == "demo" && g.schema == 1 && g.generator == 1 && g.projection == 1);
    digest(g.head);
    digest(g.source_revision);
    digest(g.definition_fingerprint);
    const auto current = replay_chain(bytes,evidence);
    require(current.revision == g.source_revision && current.head == g.head && current.fingerprint == g.definition_fingerprint,
            ReplayError::invalid_digest);
    return project(g,current.pages,current.relation);
} catch (ReplayError error) {
    return std::unexpected(error);
}

std::expected<SceneInspection, ReadError> inspect_scene(SceneSource& source) try {
    const auto before = source.observe();
    if (!before || before->project != "demo") return std::unexpected(ReadError::unverified);
    digest(before->committed_head);
    digest(before->source_revision);
    const auto tip = replay_chain(before->log,before->evidence);
    if (tip.head != before->committed_head || tip.revision != before->source_revision)
        return std::unexpected(ReadError::stale);

    // The supported writer fixes all three schemas to 1. Only the verified
    // chain defines the generation, file inventory and expected contents.
    Generation generation{before->project,tip.head,tip.revision,tip.fingerprint,1,1,1};
    auto ref = project(generation,tip.pages,tip.relation);
    auto manifest = source.artifact("manifest.json");
    if (!manifest) return std::unexpected(ReadError::incomplete);
    const auto current=matches_inventory(ref,*manifest);
    if (!current) return std::unexpected(current.error());
    const bool lagging=!*current;
    if (lagging) {
        // Only a route-only, same-revision, immediately preceding transaction.
        // The verified log, never a projected head, determines the candidate.
        const string_view log=before->log;
        const auto end=log.substr(0,log.size()-1).rfind('\n');
        if (end==log.npos || !before->evidence.empty())
            return std::unexpected(ReadError::inventory_mismatch);
        const auto prior=replay_chain(log.substr(0,end+1),{});
        if (prior.revision!=tip.revision || prior.head==tip.head)
            return std::unexpected(ReadError::inventory_mismatch);
        Generation previous{before->project,prior.head,prior.revision,prior.fingerprint,1,1,1};
        ref=project(previous,prior.pages,prior.relation);
        if (!matches_inventory(ref,*manifest).value_or(false))
            return std::unexpected(ReadError::inventory_mismatch);
    }
    bool missing=false;
    Snapshot snapshot{std::move(*manifest),{}};
    for (const auto& entry : ref.entries) {
        if (entry.path=="scene-manifest.json") {
            auto scene=source.scene_manifest();
            if (scene) snapshot.files.push_back({entry.path,std::move(*scene)});
            else if (scene.error()==ManifestError::absent) missing=true;
            else return std::unexpected(ReadError::incomplete);
            continue;
        }
        auto bytes = source.artifact(entry.path);
        if (!bytes) return std::unexpected(ReadError::incomplete);
        snapshot.files.push_back({entry.path,std::move(*bytes)});
    }
    if (missing) {
        if (lagging || !only_scene_manifest_absent(ref,generation,snapshot))
            return std::unexpected(ReadError::incomplete);
        auto again=source.scene_manifest();
        if (again || again.error()!=ManifestError::absent) return std::unexpected(ReadError::stale);
    } else {
        const auto checked = check_scene_snapshot(ref,lagging ? ref.generation : generation,snapshot);
        if (!checked) return std::unexpected(checked.error());
    }

    if (lagging && source.artifact("manifest.json")!=snapshot.ownership_manifest)
        return std::unexpected(ReadError::stale);
    // Equality with the verified first sample covers all log bytes and
    // evidence, including changes that leave the source revision untouched.
    const auto after = source.observe();
    if (!after) return std::unexpected(ReadError::unverified);
    if (*after != *before) return std::unexpected(ReadError::stale);
    if (lagging) return StaleManifest{generation.project,generation.head,ref.generation.source_revision};
    if (missing) return MissingManifest{generation.project,generation.head};
    CurrentScene result{std::move(generation),std::move(snapshot),{},ref.scene_ids,{},{}};
    for (const auto& page : tip.pages) {
        result.canonical_scenes.push_back(page.scene);
        result.source_lines.push_back(page.source_line);
        result.direct_counts.push_back(static_cast<unsigned>(page.entries.size()));
    }
    return result;
} catch (ReplayError error) {
    return std::unexpected(error == ReplayError::digest_failed ?
                           ReadError::digest_failed : ReadError::unverified);
}

std::expected<CurrentScene, ReadError> read_current_scene(SceneSource& source) {
    auto result=inspect_scene(source);
    if (!result) return std::unexpected(result.error());
    if (auto scene=std::get_if<CurrentScene>(&*result)) return std::move(*scene);
    if (std::holds_alternative<StaleManifest>(*result)) return std::unexpected(ReadError::stale);
    return std::unexpected(ReadError::incomplete);
}
}
