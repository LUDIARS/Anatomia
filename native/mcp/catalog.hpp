#pragma once
#include "registry.hpp"
#include "../dag/hash.hpp"
#include <charconv>

namespace anatomia::mcp::detail {
// Only the compact serialization emitted by writeDomainLocator. Returning
// those bytes preserves field order and UTF-8 in Node's nested text response.
inline bool catalog_v1(std::string_view bytes,std::string_view project) {
    using std::string;
    using std::string_view;
    cache::detail::Record in{bytes};
    auto take=[&](string_view token) {
        if (!in.rest.starts_with(token)) return false;
        in.rest.remove_prefix(token.size());
        return true;
    };
    auto field=[&](string_view key,string& value) {
        if (!take(key) || !in.rest.starts_with('"') || !in.text(value) ||
            value.empty() || value.size()>1024) return false;
        return std::ranges::none_of(value,[](unsigned char c){return c<32 || c==127;});
    };
    string id,hash,date;
    if (!field(R"({"version":1,"projectId":)",id) || id!=project ||
        !field(R"(,"fingerprint":)",hash) || hash.size()!=64 ||
        hash.find_first_not_of("0123456789abcdef")!=string::npos ||
        !field(R"(,"preparedAt":)",date) || !timestamp(date) ||
        !take(R"(,"freshness":"unchecked","domains":[)")) return false;
    if (take("]}")) return in.rest.empty();
    std::set<string> identities;
    do {
        string domain,layer,name,shard;
        if (identities.size()>=256 || !field(R"({"id":)",domain) ||
            !field(R"(,"layer":)",layer) || (layer!="business" && layer!="program") ||
            !field(R"(,"name":)",name) || !take(R"(,"functionCount":)")) return false;
        const auto start=in.rest.data();
        unsigned long long count{};
        const auto [end,ec]=std::from_chars(start,start+in.rest.size(),count);
        if (ec!=std::errc{} || count>9007199254740991ULL ||
            (*start=='0' && end-start!=1)) return false;
        in.rest.remove_prefix(end-start);
        const auto identity=layer+'\0'+domain;
        const auto digest=dag::sha256_hex(identity);
        if (!identities.insert(identity).second || !digest || !field(R"(,"shard":)",shard) ||
            shard!=digest->substr(0,24)+".json" || !take("}")) return false;
    } while (take(","));
    return take("]}") && in.rest.empty();
}

inline std::optional<std::string> active_generation(std::string_view pointer) {
    constexpr std::string_view prefix=R"({"generation":")";
    if (pointer.size()!=prefix.size()+38 || !pointer.starts_with(prefix) ||
        !pointer.ends_with("\"}")) return {};
    const auto id=pointer.substr(prefix.size(),36);
    for (unsigned i=0;i<36;++i) {
        const bool dash=i==8 || i==13 || i==18 || i==23;
        if (dash ? id[i]!='-' : !std::string_view("0123456789abcdef").contains(id[i])) return {};
    }
    if (id[14]!='4' || !std::string_view("89ab").contains(id[19])) return {};
    return std::string(id);
}
}
