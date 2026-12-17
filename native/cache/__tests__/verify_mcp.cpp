// Isolated verify context. No provider or write path.
#include "../../knowledge/scene_mcp.hpp"
#include "../../dag/typescript.hpp"
#include "../duplication.hpp"
#include <cmath>
#include <iostream>
#include <filesystem>
#include <fstream>

namespace {
using namespace anatomia;
using std::string;
using std::string_view;

cache::CardBytes get(string_view key) {
    // Only generated SHA-256 names in a private synthetic Node store.
    const auto path = string(key)+".json";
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

std::optional<string> verify(string_view diff, std::span<const cache::CardQuery> domains) {
    // Node defaults pathless snippets to C++ and assigns anchors at <diff>.
    if (diff.size()>128) return {};
    auto fn = dag::anchor_source(diff,"<diff>");
    if (!fn) return {};
    const auto& name = fn->normalized.name;
    if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=string::npos)
        return {};
    const auto signature = "int " + name + "(int x)";
    if (diff != signature + "{return x;}" && diff != signature + "{return 7;}") return {};

    const auto match=cache::duplication(name+" "+signature,domains,"embed",get);
    if (!match) return {};
    return verdict(name,fn->anchors.id,*match);
}
}

int main(int argc, char** argv) {
    if (argc!=3 || string_view(argv[1])!="--fixture") return 2;
    const auto base = dag::typescript_definitions(
        "async function pick(x){const a=await load(x);if(a)return a;return x;}","unit.ts");
    if (!base || base->size()!=1) return 2;
    const auto id=base->front().anchor.anchors.id;
    std::vector<cache::CardQuery> q{{"state-machine",{id},"stub"}};
    if (string_view(argv[2])=="verify-many") q.push_back({"adapter",{id},"stub"});
    else if (string_view(argv[2])!="verify") return 2;
    knowledge::serve_verify_mcp([&](string_view diff){return verify(diff,q);},std::cin,std::cout);
}
