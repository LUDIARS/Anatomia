// Isolated verify context. No provider or write path.
#include "../../knowledge/scene_mcp.hpp"
#include "../../dag/typescript.hpp"
#include "../../dag/target.hpp"
#include "../duplication.hpp"
#include <cmath>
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
string verdict(const string& name, const string& anchor, const cache::Match& match) {
    const bool duplicate=match.blocked();
    const string pass = duplicate ? "false" : "true";
    const string ids = "[\"" + anchor + "\"]";
    const string orphan = R"(Orphan code (no spec link). Link to a spec clause via @implements SPEC-xxx or add a spec clause:\n  - )" +
                          name + " [anchor=" + anchor + "]";
    const string warning = "New code is " + std::to_string(std::lround(match.similarity*100)) +
        R"(% similar to existing domain \")" + match.domain + R"(\" (threshold 85%). Extend the existing domain instead of reimplementing it.)";
    const auto advice = (duplicate ? "[BLOCK duplication] " + warning + "\\n\\n" : "") +
                        "[warn spec_linkage] " + orphan;
    // This context has no rules or spec links. An isolated return expression
    // adds no coupling or shared state, and has no sibling style conflict.
    return R"({"pass":)" + pass +
        R"(,"gates":[{"gate":"rule_conformance","pass":true,"anchors":[],"suggestion":null},)" +
        R"({"gate":"duplication","pass":)" + pass + R"(,"anchors":)" + (duplicate ? ids : "[]") +
        R"(,"suggestion":)" + (duplicate ? "\"" + warning + "\"" : "null") +
        R"(},{"gate":"spec_linkage","pass":false,"anchors":)" + ids + R"(,"suggestion":")" + orphan +
        R"("},{"gate":"coupling_delta","pass":true,"anchors":[],"suggestion":null},)" +
        R"({"gate":"convention_drift","pass":true,"anchors":[],"suggestion":null}],"anchors":)" +
        ids + R"(,"suggestion":")" + advice + "\"}";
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

std::optional<string> verify(const dag::SourceAnchor& fn, std::span<const cache::CardQuery> domains,
                             const cache::CardStore& store) {
    const auto& name=fn.normalized.name;
    auto match=cache::duplication(name+" int "+name+"(int x)",domains,"embed",store);
    if (!match) return {};
    return verdict(name,fn.anchors.id,*match);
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
    return verify(*fn,cards,[](string_view key){return read_regular("cache/"+string(key)+".json");});

}
}

int main(int argc, char** argv) {
    if (argc!=3 || string_view(argv[1])!="--fixture") return 2;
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
        return verify(*fn,q,[](string_view key){return read_regular(string(key)+".json");});
    },std::cin,std::cout);
}
