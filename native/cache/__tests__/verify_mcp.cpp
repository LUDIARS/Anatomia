// Isolated single-domain verify context. No provider or write path.
#include "../../knowledge/scene_mcp.hpp"
#include "../../dag/typescript.hpp"
#include "../card.hpp"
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

// The measured embed stub emits only these two orthogonal unit vectors.
// Reject any other shape. Cosine is 1 for equal axes and 0 otherwise.
std::optional<int> axis(string_view text) {
    const auto content = dag::sha256_hex(text);
    if (!content) return {};
    const auto key = dag::sha256_hex(*content + '\0' + "embed" + '\0' + "1");
    if (!key) return {};
    const auto record = get(*key);
    if (record == R"({"vector":[1,0,0]})") return 0;
    if (record == R"({"vector":[0,1,0]})") return 1;
    return {};
}

// Inputs to the renderer are restricted to validated names, hex IDs,
// ASCII literals and pre-escaped suggestions.
string verdict(const string& name, const string& anchor, bool duplicate) {
    const string pass = duplicate ? "false" : "true";
    const string ids = "[\"" + anchor + "\"]";
    const string orphan = R"(Orphan code (no spec link). Link to a spec clause via @implements SPEC-xxx or add a spec clause:\n  - )" +
                          name + " [anchor=" + anchor + "]";
    const string warning = R"(New code is 100% similar to existing domain \"state-machine\" (threshold 85%). Extend the existing domain instead of reimplementing it.)";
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

std::optional<string> verify(string_view diff, const cache::CardQuery& q) {
    // Node defaults pathless snippets to C++ and assigns anchors at <diff>.
    if (diff.size()>128) return {};
    auto fn = dag::anchor_source(diff,"<diff>");
    if (!fn) return {};
    const auto& name = fn->normalized.name;
    if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=string::npos)
        return {};
    const auto signature = "int " + name + "(int x)";
    if (diff != signature + "{return x;}" && diff != signature + "{return 7;}") return {};

    const auto card = cache::read_checked_card(q,get);
    if (!card) return {};
    // Limit this acceptance fixture to the exact Node card, including its
    // summary and rule, since the cache key alone does not bind the payload.
    if (dag::sha256_hex(card->bytes) != "c5e469fc0f1c3c2406aa5d39830295a9f9ae757d6d5defe1c5014e0a26b5110a")
        return {};
    const auto changed = axis(name + " " + signature);
    const auto domain = axis(card->embedding_text);
    if (!changed || !domain) return {};
    const double cosine = *changed == *domain ? 1.0 : 0.0;
    return verdict(name,fn->anchors.id,cosine >= 0.85);
}
}

int main(int argc, char** argv) {
    if (argc!=3 || string_view(argv[1])!="--fixture" || string_view(argv[2])!="verify") return 2;
    const auto base = dag::typescript_definitions(
        "async function pick(x){const a=await load(x);if(a)return a;return x;}","unit.ts");
    if (!base || base->size()!=1) return 2;
    const cache::CardQuery q{"state-machine",{base->front().anchor.anchors.id},"stub"};
    knowledge::serve_verify_mcp([&](string_view diff){return verify(diff,q);},std::cin,std::cout);
}
