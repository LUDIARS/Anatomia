#include "scene_mcp.hpp"
#include "scene_annotations.hpp"
#include "migration_plan.hpp"
#include <istream>
#include <algorithm>
#include <charconv>
#include <map>
#include <ostream>

namespace anatomia::knowledge {
namespace {
using std::string;
using std::string_view;

// The fixture wire subset accepts objects, printable ASCII strings and
// integer IDs. Only diff values also accept escaped CR and LF.
struct Invalid {};
void expect(bool ok) { if (!ok) throw Invalid{}; }

struct Value {
    enum Kind { object, text, integer } kind = object;
    string_view token;
    std::map<string_view,Value> fields;

    const Value* get(string_view key) const {
        auto it = fields.find(key);
        return it == fields.end() ? nullptr : &it->second;
    }
    string_view token_of(string_view key) const {
        const auto* child = get(key);
        return child ? child->token : string_view{};
    }
    bool only(std::initializer_list<string_view> keys) const {
        if (kind != object) return false;
        for (const auto& [key,value] : fields) {
            bool known = false;
            for (auto k : keys) if (key == k) known = true;
            if (!known) return false;
        }
        return true;
    }
};

struct Parser {
    string_view rest;
    bool take(char c) {
        const auto pos = rest.find_first_not_of(" \t\r");
        expect(pos != string_view::npos);
        rest.remove_prefix(pos);
        if (rest.front() != c) return false;
        rest.remove_prefix(1);
        return true;
    }
    string_view quoted(bool diff=false) {
        expect(take('"'));
        const auto n = rest.find('"');
        expect(n != string_view::npos);
        const auto text = rest.substr(0,n);
        for (std::size_t i=0;i<text.size();++i) {
            const unsigned char c=text[i];
            expect(c>=32 && c<127);
            if (c=='\\') {
                ++i;
                expect(diff && i<text.size() && (text[i]=='n' || text[i]=='r'));
            }
        }
        rest.remove_prefix(n+1);
        return text;
    }
    Value parse(unsigned depth = 0, bool diff=false) {
        expect(depth < 8);
        Value v;
        if (take('{')) {
            if (take('}')) return v;
            do {
                auto key = quoted();
                expect(take(':'));
                expect(v.fields.emplace(key,parse(depth+1,key=="diff")).second);
            } while (take(','));
            expect(take('}'));
        } else if (rest.front() == '"') {
            v.kind = Value::text;
            v.token = quoted(diff);
        } else {
            v.kind = Value::integer;
            const auto n = rest.find_first_not_of("0123456789");
            expect(n > 0 && n <= 15 && (n == 1 || rest.front() != '0'));
            v.token = rest.substr(0,n);
            rest.remove_prefix(n);
        }
        return v;
    }
};

string quote(string_view s,bool validated_utf8=false) {
    string out = "\"";
    for (unsigned char c : s) {
        expect(c >= 32 && (c < 127 || validated_utf8));
        if (c == '"' || c == '\\') out += '\\';
        out += char(c);
    }
    return out + '"';
}

const string failure = R"({"isError":true,"content":[{"type":"text","text":"Scene inspection unavailable"}]})";

struct CheckedScene {
    SceneInspection inspection;
    std::map<string,string> notes;
};

std::optional<CheckedScene> checked_scene(SceneSource& source) {
    auto* annotated=dynamic_cast<AnnotatedSource*>(&source);
    auto files=annotated ? annotated->annotations() : std::optional<AnnotationFiles>{AnnotationFiles{}};
    if (!files) return {};
    auto notes=annotations::parse(*files);
    if (!notes) return {};
    auto inspection=inspect_scene(source);
    if (!inspection || (annotated && annotated->annotations()!=files)) return {};
    if (const auto* current=std::get_if<CurrentScene>(&*inspection)) {
        if (current->canonical_scenes.size()!=current->scene_ids.size()) return {};
        for (const auto& [id,json]:*notes)
            if (std::ranges::find(current->scene_ids,id)==current->scene_ids.end()) return {};
    } else if (!notes->empty()) return {};
    return CheckedScene{std::move(*inspection),std::move(*notes)};
}

struct Status {
    string project,head,revision,state,reason;

    string json(bool pretty) const {
        const string sep=pretty?",\n  ":",";
        const string colon=pretty?": ":":";
        string reasons="[]";
        if (!reason.empty()) reasons=pretty?"[\n    "+quote(reason)+"\n  ]":"["+quote(reason)+"]";
        return string(pretty?"{\n  ":"{")+quote("projectId")+colon+quote(project)+
            sep+quote("knowledgeHead")+colon+quote(head)+
            sep+quote("sourceRevision")+colon+(revision.empty()?"null":quote(revision))+
            sep+quote("rebuildRequired")+colon+(reason.empty()?"false":"true")+
            sep+quote("sceneProjection")+colon+quote(state)+
            sep+quote("staleReasons")+colon+reasons+(pretty?"\n}":"}");
    }
};

Status describe(const SceneInspection& inspection) {
    if (const auto* m=std::get_if<MissingManifest>(&inspection))
        return {m->project,m->head,{},"missing","manifest-missing"};
    if (const auto* s=std::get_if<StaleManifest>(&inspection))
        return {s->project,s->head,s->source_revision,"stale","knowledge-head-mismatch"};
    const auto& g=std::get<CurrentScene>(inspection).generation;
    return {g.project,g.head,g.source_revision,"current",{}};
}

std::optional<string> scene_json(const CheckedScene& checked) {
    auto* current=std::get_if<CurrentScene>(&checked.inspection);
    if (!current) return {};
    const auto& notes=checked.notes;
    // Only the checked, owned manifest and independently replayed scenes.
    string manifest;
    for (const auto& file : current->snapshot.files)
        if (file.path == "scene-manifest.json") manifest = file.bytes;
    if (!manifest.ends_with("}\n")) return {};
    manifest.pop_back();
    string scenes;
    std::size_t index=0;
    for (auto& page : current->canonical_scenes) {
        const auto note=notes.find(current->scene_ids[index++]);
        if (!page.ends_with('}')) return {};
        if (!scenes.empty()) scenes += ',';
        scenes += page.substr(0,page.size()-1) + R"(,"annotation":)" + (note==notes.end() ? "null" : note->second) + "}";
    }
    const auto result = R"({"manifest":)" + manifest + R"(,"scenes":[)" + scenes +
                        R"(],"observations":[],"stale":false,"staleReasons":[]})";
    return result;
}

// Input is the compact JSON already produced for MCP. Preserve punctuation
// inside strings and empty containers as JSON.stringify(value, null, 2) does.
string indent_checked_json(string_view json) {
    string out;
    std::size_t depth=0;
    bool quoted=false,escaped=false;
    auto newline=[&]{out+='\n';out.append(2*depth,' ');};
    for (std::size_t i=0;i<json.size();++i) {
        const char ch=json[i];
        if (quoted) {
            out+=ch;
            if (escaped) escaped=false;
            else if (ch=='\\') escaped=true;
            else if (ch=='"') quoted=false;
        } else if (ch=='{' || ch=='[') {
            out+=ch;
            if (i+1<json.size() && json[i+1]==(ch=='{'?'}':']')) out+=json[++i];
            else {++depth;newline();}
        } else if (ch=='}' || ch==']') {
            if (!depth) return {};
            --depth;newline();out+=ch;
        } else {
            out+=ch;
            if (ch=='"') quoted=true;
            if (ch==':') out+=' ';
            if (ch==',') newline();
        }
    }
    if (depth || quoted) return {};
    return out;
}

string inspect(SceneSource& source,bool status) {
    auto checked=checked_scene(source);
    if (!checked) return failure;
    if (status) {
        auto result=describe(checked->inspection).json(false);
        return R"({"content":[{"type":"text","text":)"+quote(result)+"}]}";
    }
    auto result=scene_json(*checked);
    if (!result) return failure;
    return R"({"content":[{"type":"text","text":)" + quote(*result,true) + "}]}";
}

string error(const string& id, int code, string_view message) {
    return R"({"jsonrpc":"2.0","id":)" + id + R"(,"error":{"code":)" +
           std::to_string(code) + R"(,"message":)" + quote(message) + "}}";
}

enum class State { initial, negotiated, ready };
std::optional<FunctionQuery> function_query(const Value& args) {
    if (!args.only({"project","domainId","layer","name","limit","offset"})) return {};
    for (auto key:{"domainId","layer","name"})
        if (auto v=args.get(key);v && v->kind!=Value::text) return {};
    FunctionQuery q{args.token_of("domainId"),args.token_of("layer"),args.token_of("name")};
    if (q.domain.empty() || (args.get("layer") && q.layer!="business" && q.layer!="program")) return {};
    auto number=[&](string_view key,std::size_t& out) {
        auto v=args.get(key);
        if (!v) return true;
        if (v->kind!=Value::integer) return false;
        auto end=v->token.data()+v->token.size();
        auto [ptr,ec]=std::from_chars(v->token.data(),end,out);
        return ptr==end && ec==std::errc{};
    };
    if (!number("limit",q.limit) || !q.limit || !number("offset",q.offset)) return {};
    if (q.limit>200) q.limit=200;
    return q;
}

std::optional<string> checked_plan(PlanSource& source,bool pretty) {
    auto files=source.legacy();
    if (!files) return {};
    auto scene=read_current_scene(source);
    if (!scene) return {};
    auto result=migration::plan(scene->generation,*files);
    if (!result) return {};
    if (pretty) *result=indent_checked_json(*result);
    if (result->empty() || source.legacy()!=files) return {};
    return result;
}

string dispatch(string_view line, State& state, SceneSource* source, const CachedVerify& verify, const ProjectBinding& projects) {
    Parser parser{line};
    const auto request = parser.parse();
    expect(parser.rest.find_first_not_of(" \r\t") == string_view::npos);
    const auto* id = request.get("id");
    if (!request.only({"jsonrpc","method","params","id"}) ||
        request.token_of("jsonrpc") != "2.0" || request.token_of("method").empty() ||
        (id && id->kind == Value::object))
        return error("null",-32600,"Invalid request");
    const auto method = request.token_of("method");
    const Value empty;
    const auto* params = request.get("params");
    if (!params) params = &empty;
    if (!id) {
        if (state == State::negotiated && method == "notifications/initialized" && params->only({}))
            state = State::ready;
        return {};
    }
    const string key = id->kind == Value::text ? quote(id->token) : string(id->token);
    const auto success = [&](const string& data) {
        return R"({"jsonrpc":"2.0","id":)" + key + R"(,"result":)" + data + "}";
    };
    if (method == "initialize" && state == State::initial) {
        const auto* info = params->get("clientInfo");
        const auto* caps = params->get("capabilities");
        if (!params->only({"clientInfo","capabilities","protocolVersion"}) ||
            params->token_of("protocolVersion") != "2025-11-25" || !caps || !caps->only({}) ||
            !info || !info->only({"name","version"}) || info->token_of("name").empty() ||
            info->token_of("version").empty() || info->get("name")->kind != Value::text ||
            info->get("version")->kind != Value::text) return error(key,-32602,"Unsupported initialization");
        state = State::negotiated;
        if (projects.domains)
            return success(R"({"protocolVersion":"2025-11-25","capabilities":{"tools":{}},"serverInfo":{"name":"anatomia-isolated-map","version":"0.1.0"}})");
        if (projects.request)
            return success(R"({"protocolVersion":"2025-11-25","capabilities":{"tools":{}},"serverInfo":{"name":"anatomia-isolated-git","version":"0.1.0"}})");
        return success(R"({"protocolVersion":"2025-11-25","capabilities":{"tools":{}},"serverInfo":{"name":"anatomia-scene-fixture","version":"0.1.0"}})");
    }
    if (state != State::ready) return error(key,-32002,"Not initialized");
    if (method == "ping") return success("{}");
    if (projects.domains) {
        if (method=="tools/list" && params->only({}))
            return success(R"({"tools":[{"name":"anatomia.map.domains","description":"Read a prepared business and program domain catalog. Freshness unchecked.","inputSchema":{"type":"object","properties":{"project":{"type":"string"}},"additionalProperties":false}},{"name":"anatomia.map.functions","description":"Read one prepared domain function page. Freshness unchecked.","inputSchema":{"type":"object","properties":{"domainId":{"type":"string"},"layer":{"enum":["business","program"]},"project":{"type":"string"},"name":{"type":"string"},"offset":{"type":"integer","minimum":0},"limit":{"type":"integer","minimum":1}},"required":["domainId"],"additionalProperties":false}},{"name":"anatomia.map.function","description":"Find prepared domains and locations by anchor. Freshness unchecked.","inputSchema":{"type":"object","properties":{"anchor":{"type":"string","pattern":"^[0-9a-f]{16}$"},"project":{"type":"string"}},"required":["anchor"],"additionalProperties":false}}]})");
        if (method!="tools/call") return error(key,-32601,"Method not found");
        const auto tool=params->token_of("name");
        if (!params->only({"name","arguments"}) || (tool!="anatomia.map.domains" &&
            (tool!="anatomia.map.functions" || !projects.functions) &&
            (tool!="anatomia.map.function" || !projects.lookup)))
            return error(key,-32602,"Unsupported tool");
        const auto* args=params->get("arguments");
        const auto* project=args ? args->get("project") : nullptr;
        if (!project || project->kind==Value::text) {
            auto id=project ? project->token : string_view(projects.selected);
            std::optional<string> response;
            if (tool=="anatomia.map.domains") {
                if (!args || args->only({"project"})) response=projects.domains(id);
            } else if (args && tool=="anatomia.map.function") {
                auto anchor=args->get("anchor");
                if (args->only({"anchor","project"}) && anchor && anchor->kind==Value::text)
                    response=projects.lookup(id,anchor->token);
            } else if (args) {
                if (auto q=function_query(*args)) response=projects.functions(id,*q);
            }
            if (response) return success(R"({"content":[{"type":"text","text":)"+quote(*response,true)+"}]}");
        }
        return success(R"({"isError":true,"content":[{"type":"text","text":"Prepared catalog unavailable"}]})");
    }
    if (verify || projects.request) {
        if (method == "tools/list" && params->only({})) {
            string tools=R"({"tools":[{"name":"anatomia.verify","description":"Verify a supported synthetic C++ snippet using cached evidence only.","inputSchema":{"type":"object","properties":{"diff":{"type":"string"},"project":{"type":"string"}},"required":["diff"],"additionalProperties":false}})";
            if (projects.request) tools+=R"schema(,{"name":"anatomia.projects.analyze","description":"Analyze a project (cache-aware) and report file/function counts.","inputSchema":{"type":"object","properties":{"project":{"type":"string","description":"Project id (defaults to selected)"}},"additionalProperties":false}})schema";
            if (projects.list) tools+=R"(,{"name":"anatomia.projects.list","description":"List registered projects and the currently selected project id.","inputSchema":{"type":"object","properties":{},"additionalProperties":false}})";
            if (projects.find) tools+=R"(,{"name":"anatomia.find","description":"Find C++ function definitions in a pinned project.","inputSchema":{"type":"object","properties":{"name":{"type":"string"},"project":{"type":"string"},"mode":{"enum":["exact","prefix","substring"]},"limit":{"type":"integer","minimum":1}},"required":["name"],"additionalProperties":false}})";
            if (projects.find) {
                for (const string op:{"callers","callees"})
                    tools+=R"(,{"name":"anatomia.)"+op+R"(","description":"Direct C++ )"+op+R"(","inputSchema":{"type":"object","properties":{"symbol":{"type":"string"},"project":{"type":"string"},"limit":{"type":"integer","minimum":1}},"required":["symbol"],"additionalProperties":false}})";
                tools+=R"(,{"name":"anatomia.impact","description":"Reachable C++ anchors","inputSchema":{"type":"object","properties":{"anchor":{"type":"string"},"project":{"type":"string"}},"required":["anchor"],"additionalProperties":false}})";
            }
            return success(tools+"]}");
        }
        if (method != "tools/call") return error(key,-32601,"Method not found");
        if (!params->only({"name","arguments"})) return error(key,-32602,"Unsupported parameters");
        if (projects.list && params->token_of("name")=="anatomia.projects.list") {
            const auto* args=params->get("arguments");
            if (!args || args->only({})) {
                const auto result=projects.list();
                if (result) return success(R"({"content":[{"type":"text","text":)"+quote(*result)+"}]}");
            }
            return success(R"({"isError":true,"content":[{"type":"text","text":"Project registry unavailable"}]})");
        }
        // Request-local identity. Never change the registry selection.
        const auto* args=params->get("arguments");
        const auto* supplied=args ? args->get("project") : nullptr;
        const string_view id_arg=supplied ? supplied->token : string_view(projects.selected);
        const bool valid_id=(!supplied || supplied->kind==Value::text) && !id_arg.empty();
        const auto operation=params->token_of("name");
        const bool find=operation=="anatomia.find", impact=operation=="anatomia.impact";
        if (projects.find && (find || impact || operation=="anatomia.callers" || operation=="anatomia.callees")) {
            const auto fail=success(R"({"isError":true,"content":[{"type":"text","text":"Symbol lookup unavailable"}]})");
            if (!valid_id || !args || !(find ? args->only({"project","name","mode","limit"}) :
                impact ? args->only({"project","anchor"}) : args->only({"project","symbol","limit"}))) return fail;
            auto name=args->get(find?"name":impact?"anchor":"symbol"),mode=args->get("mode"),limit=args->get("limit");
            if (!name || name->kind!=Value::text || (mode && mode->kind!=Value::text)) return fail;
            FindQuery query{name->token,mode ? mode->token : "exact",20,operation};
            if (limit) {
                if (limit->kind!=Value::integer) return fail;
                const auto end=limit->token.data()+limit->token.size();
                auto [pos,ec]=std::from_chars(limit->token.data(),end,query.limit);
                if (ec!=std::errc{} || pos!=end || !query.limit) return fail;
            }
            const auto result=projects.find(id_arg,query);
            if (!result) return fail;
            return success(R"({"content":[{"type":"text","text":)"+quote(*result)+"}]}");
        }
        if (projects.request && params->token_of("name")=="anatomia.projects.analyze") {
            if ((!args || args->only({"project"})) && valid_id) {
                const auto result=projects.request(id_arg,std::nullopt);
                if (result) return success(R"({"content":[{"type":"text","text":)"+quote(*result)+"}]}");
            }
            return success(R"({"isError":true,"content":[{"type":"text","text":"Project analysis unavailable"}]})");
        }
        if (params->token_of("name") != "anatomia.verify")
            return error(key,-32602,"Unsupported tool or parameters");
        if (args && args->only({"diff","project"}) && args->get("diff") &&
            args->get("diff")->kind == Value::text &&
            valid_id) {
            string diff;
            const auto raw=args->token_of("diff");
            for (std::size_t i=0;i<raw.size();++i) {
                if (raw[i]=='\\') diff+=raw[++i]=='n' ? '\n' : '\r';
                else diff+=raw[i];
            }
            const auto verdict=projects.request ? projects.request(id_arg,diff)
                : id_arg=="demo" ? verify(diff) : std::nullopt;
            if (verdict)
                return success(R"({"content":[{"type":"text","text":)" + quote(*verdict) + "}]}");
        }
        return success(R"({"isError":true,"content":[{"type":"text","text":"Cached verification unavailable"}]})");
    }
    if (auto* plan=dynamic_cast<PlanSource*>(source)) {
        if (method=="tools/list" && params->only({}))
            return success(R"({"tools":[{"name":"anatomia.knowledge.migration.plan","description":"Preview legacy domains in the isolated demo. No apply operation.","inputSchema":{"type":"object","properties":{"project":{"type":"string"}},"additionalProperties":false}}]})");
        if (method!="tools/call") return error(key,-32601,"Method not found");
        if (!params->only({"name","arguments"}) || params->token_of("name")!="anatomia.knowledge.migration.plan")
            return error(key,-32602,"Unsupported tool");
        const auto* args=params->get("arguments");
        const auto fail=success(R"({"isError":true,"content":[{"type":"text","text":"Migration plan unavailable"}]})");
        if (args && (!args->only({"project"}) || (args->get("project") && args->token_of("project")!="demo")))
            return fail;
        auto result=checked_plan(*plan,false);
        if (!result) return fail;
        return success(R"({"content":[{"type":"text","text":)"+quote(*result)+"}]}");
    }
    if (method == "tools/list" && params->only({}))
        return success(R"schema({"tools":[{"name":"anatomia.scenes","description":"Read the revision-validated canonical scene manifest without mutating the repository.","inputSchema":{"type":"object","properties":{"project":{"type":"string","description":"Project id (defaults to selected)"}},"additionalProperties":false}},{"name":"anatomia.knowledge.status","description":"Read the validated demo knowledge head and source revision. Incomplete or stale inputs are rejected.","inputSchema":{"type":"object","properties":{"project":{"type":"string"}},"additionalProperties":false}}]})schema");
    if (method != "tools/call") return error(key,-32601,"Method not found");
    const bool status=params->token_of("name")=="anatomia.knowledge.status";
    if (!params->only({"name","arguments"}) || (!status && params->token_of("name") != "anatomia.scenes"))
        return error(key,-32602,"Unsupported tool or parameters");
    const auto* args = params->get("arguments");
    if (args && (!args->only({"project"}) || (args->get("project") && args->token_of("project") != "demo")))
        return success(failure);
    return success(inspect(*source,status));
}


void serve(SceneSource* source, const CachedVerify& verify, std::istream& in, std::ostream& out, const ProjectBinding& projects) {
    State state = State::initial;
    string line;
    char c;
    while (in.get(c)) {
        if (c != '\n') {
            if (line.size() >= 8192) {
                out << error("null",-32700,"Message too large") << std::endl;
                return;
            }
            line += c;
            continue;
        }
        try {
            auto response = dispatch(line,state,source,verify,projects);
            if (!response.empty()) out << response << std::endl;
        } catch (Invalid) {
            out << error("null",-32700,"Invalid or unsupported JSON") << std::endl;
        }
        line.clear();
    }
}
}

int scenes_cli(SceneSource& source,std::span<const std::string_view> args,std::ostream& out) {
    if (args.empty() || args.front()!="scenes") return 2;
    bool json=false,registered=false;
    for (std::size_t i=1;i<args.size();++i) {
        if (!json && (args[i]=="--json" || args[i]=="-j")) json=true;
        else if (!registered && (args[i]=="--project" || args[i]=="-p")) {
            if (++i>=args.size() || args[i]!="demo") return 2;
            registered=true;
        } else return 2;
    }
    if (!registered) return 2; // Omission in Node requests a separate one-off analysis.
    auto checked=checked_scene(source);
    if (!checked) return 2;
    const auto* scene=std::get_if<CurrentScene>(&checked->inspection);
    if (!scene || scene->generation.project!="demo") return 2;
    // replay::page verifies kind, source range, empty domain list and equal
    // direct/reached entries. This CLI slice supports only route-only pages.
    for (const auto& page:scene->canonical_scenes)
        if (!page.starts_with(R"({"activeDomainIds":[],"aliases":[],"containedSceneIds":[],"elements":[],"entryCodeSymbolIds":[],)"))
            return 2;
    string result;
    if (json) {
        const auto compact=scene_json(*checked);
        if (!compact) return 2;
        result=indent_checked_json(*compact);
        if (result.empty()) return 2;
    } else {
        const auto& g=scene->generation;
        result="シーン: "+std::to_string(scene->scene_ids.size())+" canonical scenes — head "+g.head+
               "\nsource "+g.source_revision+" / schema "+std::to_string(g.projection);
        for (const auto& id:scene->scene_ids)
            result+="\n  [page] "+id+"  direct 0 / reached 0  domains: -  source: ui/page.ts:1";
    }
    out<<result<<'\n';
    return 0;
}

int knowledge_cli(SceneSource& source,std::span<const std::string_view> args,std::ostream& out) {
    if (args.size()<2 || args[0]!="knowledge") return 2;
    auto* plan=dynamic_cast<PlanSource*>(&source);
    if (args[1]!=(plan?"migration-plan":"status")) return 2;
    bool json=false,explicit_id=false;
    for (std::size_t i=2;i<args.size();++i) {
        if (!json && (args[i]=="-j" || args[i]=="--json")) json=true;
        else if (!explicit_id && (args[i]=="-p" || args[i]=="--project")) {
            if (++i>=args.size() || args[i]!="demo") return 2;
            explicit_id=true;
        } else return 2;
    }
    if (plan) {
        // Node always emits pretty JSON here. Only conflict-free previews
        // are supported; failed validation must not emit a partial draft.
        auto result=checked_plan(*plan,true);
        if (!result) return 2;
        out<<*result<<'\n';
        return 0;
    }
    auto checked=checked_scene(source);
    if (!checked) return 2;
    auto status=describe(checked->inspection);
    if (status.project!="demo") return 2;
    if (json) out<<status.json(true);
    else {
        out<<"knowledge "<<status.project<<": head "<<status.head<<" / scene "<<status.state;
        if (!status.reason.empty()) out<<" / "<<status.reason;
    }
    out<<'\n';
    return status.reason.empty()?0:1;
}

void serve_scene_mcp(SceneSource& source, std::istream& in, std::ostream& out) {
    serve(&source,{},in,out,{});
}

void serve_catalog_mcp(std::istream& in,std::ostream& out,const ProjectBinding& projects) {
    if (projects.domains) serve(nullptr,{},in,out,projects);
}

void serve_verify_mcp(const CachedVerify& verify, std::istream& in, std::ostream& out, const ProjectBinding& projects) {
    if (verify || projects.request) serve(nullptr,verify,in,out,projects);
}
}
