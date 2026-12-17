// Isolated verify context. No provider or write path.
#include "../../knowledge/scene_mcp.hpp"
#include "../../dag/typescript.hpp"
#include "../../dag/target.hpp"
#include "../duplication.hpp"
#include "../membership.hpp"
#include <cstdlib>
#include <set>
#include <cmath>
#include <algorithm>
#include <map>
#include <iostream>
#include <filesystem>
#include <fstream>

namespace {
using namespace anatomia;
using std::string;
using std::string_view;

cache::CardBytes read_regular(const string& path) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path,ec)))
        return std::unexpected(cache::CardError::miss);
    std::ifstream in(path,std::ios::binary);
    if (!in) return std::unexpected(cache::CardError::miss);
    string bytes(65537,'\0');
    in.read(bytes.data(),bytes.size());
    if (in.bad() || in.gcount()>65536) return std::unexpected(cache::CardError::unsupported_record);
    bytes.resize(in.gcount());
    return bytes;
}

// Inputs to the renderer are restricted to validated names, hex IDs,
// ASCII literals and pre-escaped suggestions.
string verdict(const dag::TranslationUnit& functions, const cache::Match& match, bool test_file) {
    const bool duplicate=match.blocked();
    const string pass = duplicate ? "false" : "true";
    string ids="[";
    std::vector<string> labels;
    for (const auto& fn:functions) {
        if (ids.size()>1) ids+=',';
        ids+="\"" + fn.anchors.id + "\"";
        labels.push_back("  - "+fn.normalized.name+" [anchor="+fn.anchors.id+"]");
    }
    ids+=']';
    // Gate anchors follow ID order, but the orphan message sorts rendered names.
    std::ranges::sort(labels);
    string orphan="Orphan code (no spec link). Link to a spec clause via @implements SPEC-xxx or add a spec clause:";
    for (const auto& label:labels) orphan+="\\n"+label;
    const string warning = "New code is " + std::to_string(std::lround(match.similarity*100)) +
        R"(% similar to existing domain \")" + match.domain + R"(\" (threshold 85%). Extend the existing domain instead of reimplementing it.)";
    string advice;
    if (duplicate) advice="[BLOCK duplication] "+warning;
    if (!test_file) {
        if (duplicate) advice+="\\n\\n";
        advice+="[warn spec_linkage] "+orphan;
    }
    const string linkage=test_file ? R"({"gate":"spec_linkage","pass":true,"anchors":[],"suggestion":null})" :
        R"({"gate":"spec_linkage","pass":false,"anchors":)" + ids + R"(,"suggestion":")" + orphan + R"("})";
    // This context has no rules or spec links. An isolated return expression
    // adds no coupling or shared state, and has no sibling style conflict.
    return R"({"pass":)" + pass +
        R"(,"gates":[{"gate":"rule_conformance","pass":true,"anchors":[],"suggestion":null},)" +
        R"({"gate":"duplication","pass":)" + pass + R"(,"anchors":)" + (duplicate ? ids : "[]") +
        R"(,"suggestion":)" + (duplicate ? "\"" + warning + "\"" : "null") +
        "}," + linkage + R"(,{"gate":"coupling_delta","pass":true,"anchors":[],"suggestion":null},)" +
        R"({"gate":"convention_drift","pass":true,"anchors":[],"suggestion":null}],"anchors":)" +
        (advice.empty() ? "[]" : ids) + R"(,"suggestion":)" +
        (advice.empty() ? "null" : "\"" + advice + "\"") + "}";

}

auto snippet(string_view diff, string_view path) -> std::optional<dag::SourceAnchor> {
    if (diff.size()>128) return {};
    auto fn=dag::anchor_source(diff,path);
    if (!fn) return {};
    const auto& name = fn->normalized.name;
    if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=string::npos)
        return {};
    const auto signature = "int " + name + "(int x)";
    if (diff != signature + "{return x;}" && diff != signature + "{return 7;}") return {};

    return std::move(*fn);
}

std::optional<string> verify(dag::TranslationUnit functions, std::span<const cache::CardQuery> domains,
                             const cache::CardStore& store, string path={}) {
    if (functions.empty()) return {};
    std::ranges::sort(functions,{},[](const auto& fn){return fn.anchors.id;});
    string text;
    for (const auto& fn:functions) {
        const auto& name=fn.normalized.name;
        if (!text.empty()) text+='\n';
        text+=name+" int "+name+"(int x)";
    }
    auto match=cache::duplication(text,domains,"embed",store);
    if (!match) return {};
    // isTestFilePath on the accepted ASCII, slash-separated .cpp paths.
    for (char& c:path) if (c>='A' && c<='Z') c+='a'-'A';
    const auto file=path.substr(path.rfind('/')+1);
    const bool test_file=("/"+path).contains("/__tests__/") || file.contains(".test.") || file.contains(".spec.");
    return verdict(functions,*match,test_file);
}

bool directory(const char* path) {
    std::error_code ec;
    return std::filesystem::is_directory(std::filesystem::symlink_status(path,ec));
}

// Static analysis scope and membership-only path filters from the synthetic
// project. Neither repository nor cache paths come from the MCP request.
std::optional<string> scoped_verify(string_view patch) {
    if (!directory("repo") || !directory("repo/src") || !directory("cache")) return {};
    std::vector<dag::ScopedSource> scope;
    std::vector<cache::CardQuery> cards;
    std::vector<string> names;
    for (string domain:{"left","right"}) {
        string path="src/"+domain+".cpp";
        auto bytes=read_regular("repo/"+path);
        if (!bytes || !bytes->ends_with('\n')) return {};
        auto base=snippet(string_view(*bytes).substr(0,bytes->size()-1),path);
        if (!base) return {};
        names.push_back(base->normalized.name);
        cards.push_back({domain,{base->anchors.id},"stub"});
        scope.push_back({path,std::move(*bytes)});
    }
    auto target=dag::resolve_replacement(scope,patch);
    if (!target) return {};
    auto fn=snippet(target->postimage,scope[target->index].path);
    if (!fn || fn->normalized.name!=names[target->index] ||
        fn->anchors.id==cards[target->index].anchors.front()) return {};
    // The patch selects one file. Duplication still needs every nonempty
    // domain in the base analysis, including those outside the changed file.
    return verify({*fn},cards,[](string_view key){return read_regular("cache/"+string(key)+".json");});

}
namespace fs=std::filesystem;
enum class Dir { missing, valid, invalid };
Dir repo_directory(const fs::path& relative) {
    fs::path path="repo";
    for (const auto& segment:relative) {
        path/=segment;
        std::error_code ec;
        auto status=fs::symlink_status(path,ec);
        if (ec==std::errc::no_such_file_or_directory) return Dir::missing;
        if (ec || !fs::is_directory(status)) return Dir::invalid;
    }
    return Dir::valid;
}

// The fixture disables builtins. A selected directory
// is authoritative even when it contains no usable definitions.
std::optional<std::vector<cache::Membership>> definitions(const std::optional<string>& plugin) {
    std::vector<string> locations{"spec/domains","spec/data/ontology",".anatomia/domains"};
    if (plugin) {
        if (!cache::safe_relative(*plugin)) return {};
        locations={*plugin};
    }
    for (const auto& relative:locations) {
        const auto status=repo_directory(relative);
        if (status==Dir::missing) continue;
        if (status!=Dir::valid) return {};
        std::vector<cache::Membership> result;
        std::set<string> seen;
        for (const auto& entry:fs::directory_iterator(fs::path("repo")/relative)) {
            if (entry.path().extension()!=".json" || entry.path().filename()=="builtins.json" ||
                result.size()>=64) return {};
            auto bytes=read_regular(entry.path().string());
            if (!bytes) return {};
            auto def=cache::parse_membership(*bytes);
            if (!def || !seen.insert(def->domain).second) return {};
            result.push_back(std::move(*def));
        }
        return result;
    }
    return {};
}

// Require complete functions in each image. Constrain the synthetic gates to
// local arithmetic, with no calls, external state or additional dependencies.
using Functions = std::map<std::size_t,dag::SourceAnchor>;
std::optional<Functions> complete_functions(string_view bytes,const string& path) {
    Functions result;
    std::set<string> names;
    std::size_t row=0;
    while (!bytes.empty()) {
        auto n=bytes.find('\n');
        if (n==bytes.npos || ++row>32) return {};
        auto text=bytes.substr(0,n);
        bytes.remove_prefix(n+1);
        if (text.empty()) continue;
        const auto start=row;
        std::optional<dag::SourceAnchor> fn;
        if (text.ends_with(" {")) {
            const auto end=bytes.find("\n}\n");
            if (end==bytes.npos || end>256 || text.size()>128) return {};
            auto body=bytes.substr(0,end);
            const auto whole=string(text)+"\n"+string(body)+"\n}";
            bytes.remove_prefix(end+3);
            std::set<char> locals;
            while (body.contains('\n')) {
                auto line=body.substr(0,body.find('\n'));
                // int <lowercase local> = x +/- <digit>;
                if (line.size()!=16 || !line.starts_with("  int ") || line[6]<'a' ||
                    line[6]>'z' || line[6]=='x' || !locals.insert(line[6]).second ||
                    line.substr(7,5)!=" = x " || (line[12]!='+' && line[12]!='-') ||
                    line[13]!=' ' || line[14]<'0' || line[14]>'9' || line[15]!=';') return {};
                body.remove_prefix(line.size()+1);
                ++row;
            }
            const bool arithmetic=body.size()==15 && body.starts_with("  return x ") &&
                (body[11]=='+' || body[11]=='-') && body[12]==' ' &&
                body[13]>='0' && body[13]<='9' && body[14]==';';
            if (body!="  return x;" && body!="  return 7;" && !arithmetic) return {};
            row+=2;
            if (row>32) return {};
            auto parsed=dag::anchor_source(whole,path);
            if (!parsed || text!="int "+parsed->normalized.name+"(int x) {" ||
                parsed->normalized.name.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=string::npos)
                return {};
            fn=std::move(*parsed);
        } else fn=snippet(text,path);
        if (!fn || !names.insert(fn->normalized.name).second || names.size()>4) return {};
        result.emplace(start,std::move(*fn));
    }
    if (result.empty()) return {};
    return result;
}

std::optional<string> configured_verify(string_view patch, const std::optional<string>& plugin,
                                         const std::vector<string>& paths) {
    if (paths.empty() || paths.size()>64 || !directory("repo") || !directory("cache")) return {};
    const auto defs=definitions(plugin);
    if (!defs || defs->empty()) return {};
    std::set<string> seen;
    std::vector<dag::ScopedSource> scope;
    std::vector<Functions> base;
    for (const auto& path:paths) {
        if (!cache::safe_relative(path) || !path.ends_with(".cpp") ||
            !seen.insert(path).second || repo_directory(fs::path(path).parent_path())!=Dir::valid) return {};
        auto bytes=read_regular("repo/"+path);
        if (!bytes || !bytes->ends_with('\n')) return {};
        auto functions=complete_functions(*bytes,path);
        if (!functions) return {};
        base.push_back(std::move(*functions));
        scope.push_back({path,std::move(*bytes)});
    }
    const auto target=dag::resolve_hunks(scope,patch);
    if (!target) return {};
    const auto index=target->index;
    const auto root=fs::absolute("repo").generic_string();
    std::set<std::size_t> assigned;
    std::vector<cache::CardQuery> cards;
    for (const auto& def:*defs) {
        cache::CardQuery card{def.domain,{},"stub"};
        for (std::size_t i=0;i<paths.size();++i) {
            for (const auto& [row,fn]:base[i]) {
                const auto owns=def.owns(paths[i],root+"/"+paths[i],fn.normalized.name);
                if (!owns) return {};
                if (!*owns) continue;
                card.anchors.push_back(fn.anchors.id);
                if (i==index) assigned.insert(row);
            }
        }
        if (!card.anchors.empty()) cards.push_back(std::move(card));
    }
    dag::TranslationUnit changed;
    for (const auto& delta:target->deltas) {
        const auto before=complete_functions(delta.before,paths[index]);
        auto after=complete_functions(delta.after,paths[index]);
        if (!before || !after || before->size()!=after->size()) return {};
        if (delta.mixed && before->size()!=1) return {};
        auto next=after->begin();
        bool modified=false;
        for (const auto& [offset,fn]:*before) {
            const auto row=delta.start+offset-1;
            const auto old=base[index].find(row);
            if (old==base[index].end() || !assigned.contains(row) ||
                old->second.anchors.id!=fn.anchors.id ||
                next->second.normalized.name!=fn.normalized.name) return {};
            modified |= next->second.anchors.id!=fn.anchors.id;
            changed.push_back(std::move(next->second));
            ++next;
        }
        if (!modified) return {};
    }
    for (const auto& line:target->postimage) {
        if (!line.changed && line.text.empty()) continue;
        const auto old=base[index].find(line.row);
        if (old==base[index].end() || !assigned.contains(line.row)) return {};
        auto fn=snippet(line.text,paths[index]);
        if (!fn || fn->normalized.name!=old->second.normalized.name ||
            (fn->anchors.id!=old->second.anchors.id)!=line.changed) return {};
        changed.push_back(std::move(*fn));
    }
    return verify(std::move(changed),cards,[](string_view key){
        return read_regular("cache/"+string(key)+".json");
    },paths[index]);
}
}

int main(int argc, char** argv) {
    if (argc<3 || string_view(argv[1])!="--fixture") return 2;
    if (string_view(argv[2])=="verify-config") {
        std::optional<string> plugin;
        int first=3;
        if (argc>=5 && string_view(argv[3])=="--plugin-dir") {
            plugin=argv[4];
            first=5;
        } else if (const char* env=std::getenv("ANATOMIA_PLUGIN_DIR"); env && *env) {
            // Absolute operator paths are confined to the synthetic repository.
            // A mismatch remains an invalid override, never auto-discovery.
            std::error_code ec;
            const string root=fs::absolute("repo",ec).generic_string()+"/";
            plugin=(!ec && string_view(env).starts_with(root)) ? string(env+root.size()) : string{};
        }
        const std::vector<string> paths(argv+first,argv+argc);
        knowledge::serve_verify_mcp([&](string_view patch) -> std::optional<string> {
            try {return configured_verify(patch,plugin,paths);}
            catch (const fs::filesystem_error&) {return {};}
        },std::cin,std::cout);
        return 0;
    }
    if (argc!=3) return 2;
    if (string_view(argv[2])=="verify-target") {
        knowledge::serve_verify_mcp(scoped_verify,std::cin,std::cout);
        return 0;
    }
    const auto base = dag::typescript_definitions(
        "async function pick(x){const a=await load(x);if(a)return a;return x;}","unit.ts");
    if (!base || base->size()!=1) return 2;
    const auto id=base->front().anchor.anchors.id;
    std::vector<cache::CardQuery> q{{"state-machine",{id},"stub"}};
    if (string_view(argv[2])=="verify-many") q.push_back({"adapter",{id},"stub"});
    else if (string_view(argv[2])!="verify") return 2;
    knowledge::serve_verify_mcp([&](string_view diff) -> std::optional<string> {
        auto fn=snippet(diff,"<diff>");
        if (!fn) return {};
        return verify({*fn},q,[](string_view key){return read_regular(string(key)+".json");});
    },std::cin,std::cout);
}
