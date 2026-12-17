#pragma once
#include "registry.hpp"
#include "../dag/hash.hpp"
#include <charconv>
#include <map>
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

struct Reference {
    std::string value,raw;
};
struct FunctionRow {
    std::string anchor,name,path,prefix,comment,raw;
    unsigned long long line;
    std::vector<Reference> refs;
};

// Both queries validate every row in the requested shards, including nonmatches.
inline bool visit_shard(const Domain& domain,std::string_view bytes,
                        const std::function<bool(FunctionRow&&)>& visit) {
    using std::string;
    using std::string_view;
    cache::detail::Record in{bytes};
    auto take=[&](string_view key) {
        if (!in.rest.starts_with(key)) return false;
        in.rest.remove_prefix(key.size());
        return true;
    };
    auto text=[&](string& value) {return in.rest.starts_with('"') && in.text(value);};
    string id;
    if (!take(R"({"id":)") || !text(id) || id!=domain.id || !take(R"(,"functions":[)")) return {};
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
        if (!take(R"(,"comment":)")) return false;
        const auto start_comment=in.rest;
        if (!take("null") && !text(comment)) return false;
        FunctionRow item{anchor,name,path,string(row.substr(0,row.size()-start_comment.size())),
            string(start_comment.substr(0,start_comment.size()-in.rest.size())),{},line,{}};
        if (!take(R"(,"specRefs":[)")) return false;
        if (!take("]")) {
            do {
                const auto before=in.rest;
                string ref;
                if (!text(ref)) return false;
                item.refs.push_back({ref,string(before.substr(0,before.size()-in.rest.size()))});
            } while (take(","));
            if (!take("]")) return false;
        }
        if (!take("}")) return false;
        item.raw=row.substr(0,row.size()-in.rest.size());
        if (!visit(std::move(item))) return false;
    }
    return take("]}") && in.rest.empty();
}

inline std::optional<std::string> function_page(const Catalog& catalog,const Domain& domain,
        std::string_view bytes,knowledge::FunctionQuery q) {
    using std::string;
    auto lower=[](string s) {
        for (char& c:s) if (c>='A' && c<='Z') c+='a'-'A';
        return s;
    };
    const auto needle=lower(string(q.name));
    string page;
    std::size_t total=0,returned=0;
    if (!visit_shard(domain,bytes,[&](FunctionRow&& item) {
        const auto& name=item.name;
        if (!needle.empty()) {
            // No approximation of JS Unicode case folding.
            if (std::ranges::any_of(name,[](unsigned char c){return c>=128;})) return false;
            if (!lower(name).contains(needle)) return true;
        }
        if (total++<q.offset || returned==q.limit) return true;
        if (returned++) page+=',';
        page+=item.raw;
        return true;
    })) return {};
    return R"({"domain":)"+domain.row+R"(,"preparedAt":")"+catalog.date+
        R"(","fingerprint":")"+catalog.hash+R"(","freshness":"unchecked","total":)"+
        std::to_string(total)+R"(,"offset":)"+std::to_string(q.offset)+
        R"(,"truncated":)"+(total>q.offset && total-q.offset>returned?"true":"false")+
        R"(,"functions":[)"+page+"]}";
}

// Preserve first occurrence order. Only repeated locations get a sorted union.
struct AnchorLookup {
    using String=std::string;
    String domains;
    std::map<std::pair<String,unsigned long long>,std::size_t> index;
    std::vector<FunctionRow> rows;
    bool scan(const Domain& d,std::string_view bytes,std::string_view anchor) {
        bool included=false;
        return visit_shard(d,bytes,[&](FunctionRow&& row) {
            if (row.anchor!=anchor) return true;
            if (!included) {
                if (!domains.empty()) domains+=',';
                domains+=d.row.substr(0,d.row.find(R"(,"name":)"))+"}";
                included=true;
            }
            auto [it,first]=index.emplace(std::pair{row.path,row.line},rows.size());
            if (first) rows.push_back(std::move(row));
            else {
                auto& prior=rows[it->second];
                prior.raw.clear();
                if (prior.comment=="null") prior.comment=row.comment;
                for (auto& ref:row.refs) prior.refs.push_back(std::move(ref));
            }
            return true;
        });
    }
    std::optional<String> render(const Catalog& catalog,std::string_view anchor) const {
        String out=R"({"anchor":")"+String(anchor)+R"(","preparedAt":")"+catalog.date+
            R"(","fingerprint":")"+catalog.hash+R"(","freshness":"unchecked","domains":[)"+
            domains+R"(],"functions":[)";
        bool first=true;
        for (const auto& row:rows) {
            if (!first) out+=',';
            first=false;
            if (!row.raw.empty()) {out+=row.raw;continue;}
            std::map<String,String> refs;
            for (const auto& ref:row.refs) {
                // ASCII ordering agrees with JS UTF-16 ordering.
                if (std::ranges::any_of(ref.value,[](unsigned char c){return c>=128;})) return {};
                refs.emplace(ref.value,ref.raw);
            }
            out+=row.prefix+row.comment+R"(,"specRefs":[)";
            for (const auto& [value,raw]:refs) {
                if (out.back()!='[') out+=',';
                out+=raw;
            }
            out+="]}";
        }
        return out+"]}";
    }
};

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
