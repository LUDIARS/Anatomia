#pragma once
#include "registry.hpp"
#include "../dag/hash.hpp"
#include <charconv>
#include "../knowledge/scene_mcp.hpp"
#include "../cache/membership.hpp"

namespace anatomia::mcp::detail {
struct Domain {
    std::string id,layer,shard,row;
    unsigned long long count;
};
struct Catalog {
    std::string hash,date;
    std::vector<Domain> domains;
};
// Only the compact serialization emitted by writeDomainLocator. Returning
// those bytes preserves field order and UTF-8 in Node's nested text response.
inline bool catalog_v1(std::string_view bytes,std::string_view project,Catalog& out) {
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
    out={hash,date,{}};
    if (take("]}")) return in.rest.empty();
    std::set<string> identities;
    do {
        auto row=in.rest;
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
        out.domains.push_back({domain,layer,shard,string(row.substr(0,row.size()-in.rest.size())),count});
    } while (take(","));
    return take("]}") && in.rest.empty();
}

// Validate even rows outside the selected page. Paths are data, never opened.
inline std::optional<std::string> function_page(const Catalog& catalog,const Domain& domain,
        std::string_view bytes,knowledge::FunctionQuery q) {
    using std::string;
    using std::string_view;
    cache::detail::Record in{bytes};
    auto take=[&](string_view key) {
        if (!in.rest.starts_with(key)) return false;
        in.rest.remove_prefix(key.size());
        return true;
    };
    auto text=[&](string& value) {return in.rest.starts_with('"') && in.text(value);};
    auto lower=[](string s) {
        for (char& c:s) if (c>='A' && c<='Z') c+='a'-'A';
        return s;
    };
    const auto needle=lower(string(q.name));
    string id,page;
    if (!take(R"({"id":)") || !text(id) || id!=domain.id || !take(R"(,"functions":[)")) return {};
    std::size_t total=0,returned=0;
    for (std::size_t i=0;i<domain.count;++i) {
        if (i && !take(",")) return {};
        auto row=in.rest;
        string anchor,name,path,comment;
        if (!take(R"({"anchor":)") || !text(anchor) || anchor.size()!=16 ||
            anchor.find_first_not_of("0123456789abcdef")!=string::npos ||
            !take(R"(,"name":)") || !text(name) || name.empty() ||
            !take(R"(,"path":)") || !text(path) || !cache::safe_relative(path) ||
            !take(R"(,"line":)")) return {};
        const auto framed="/"+path+"/";
        for (auto part:{"/.git/","/.anatomia/","/dist/","/node_modules/"})
            if (framed.contains(part)) return {};
        const auto start=in.rest.data();
        unsigned long long line{};
        auto [ptr,ec]=std::from_chars(start,start+in.rest.size(),line);
        if (ec!=std::errc{} || line>9007199254740991ULL || (*start=='0' && ptr-start!=1)) return {};
        in.rest.remove_prefix(ptr-start);
        if (!take(R"(,"comment":)") || (!take("null") && !text(comment)) ||
            !take(R"(,"specRefs":[)")) return {};
        if (!take("]")) {
            do {
                string ref;
                if (!text(ref)) return {};
            } while (take(","));
            if (!take("]")) return {};
        }
        if (!take("}")) return {};
        if (!needle.empty()) {
            // No approximation of JS Unicode case folding.
            if (std::ranges::any_of(name,[](unsigned char c){return c>=128;})) return {};
            if (!lower(name).contains(needle)) continue;
        }
        if (total++<q.offset || returned==q.limit) continue;
        if (returned++) page+=',';
        page+=row.substr(0,row.size()-in.rest.size());
    }
    if (!take("]}") || !in.rest.empty()) return {};
    return R"({"domain":)"+domain.row+R"(,"preparedAt":")"+catalog.date+
        R"(","fingerprint":")"+catalog.hash+R"(","freshness":"unchecked","total":)"+
        std::to_string(total)+R"(,"offset":)"+std::to_string(q.offset)+
        R"(,"truncated":)"+(total>q.offset && total-q.offset>returned?"true":"false")+
        R"(,"functions":[)"+page+"]}";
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
