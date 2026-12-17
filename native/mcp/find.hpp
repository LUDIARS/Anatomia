#pragma once
#include "isolated.hpp"
#include <algorithm>
#include <tuple>

namespace anatomia::mcp {
// Only complete independent, non-calling definitions are accepted by
// anchor_verify_unit. No unresolved graph is reported as zero fan counts.
inline std::optional<std::string> find_symbols(const std::vector<dag::ScopedSource>& scope,
    const std::string& root, const knowledge::FindQuery& query) {
    using std::string;
    using std::string_view;
    auto lower=[](string_view value) {
        string out(value);
        for (char& c:out) if (c>='A' && c<='Z') c+='a'-'A';
        return out;
    };
    if (query.name.empty() || query.name.size()>128 || !query.limit ||
        query.name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=string_view::npos ||
        (query.mode!="exact" && query.mode!="prefix" && query.mode!="substring")) return {};
    const auto needle=lower(query.name);
    struct Hit {
        string path,name,signature,anchor;
        std::uint32_t start,end;
    };
    std::vector<Hit> exact,partial;
    for (const auto& file:scope) {
        // Restrict localeCompare to paths with byte-equivalent ordering.
        if (file.path.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789./")!=string::npos) return {};
        auto unit=dag::located_verify_unit(file.bytes,file.path);
        if (!unit) return {};
        for (std::size_t i=0;i<unit->functions.size();++i) {
            const auto& fn=unit->functions[i];
            const auto& name=fn.normalized.name;
            // A same-line tie requires Node's locale-specific name collation.
            if ((i && fn.start_line==unit->functions[i-1].start_line) ||
                fn.signature_text.find_first_of("\t\n\r")!=string::npos) return {};
            const auto key=lower(name);
            if (query.mode=="prefix" ? !key.starts_with(needle) : !key.contains(needle)) continue;
            auto& matches=(query.mode=="exact" && name==query.name) ? exact : partial;
            matches.push_back({file.path,name,fn.signature_text,fn.anchors.id,fn.start_line,unit->ends[i]});
        }
    }
    auto& hits=exact.empty() ? partial : exact;
    std::ranges::sort(hits,{},[](const Hit& h){return std::tie(h.path,h.start);});
    string out=R"({"hits":[)";
    for (std::size_t i=0;i<hits.size() && i<query.limit;++i) {
        const auto& h=hits[i];
        if (i) out+=',';
        // Registry and the strict C++ source gate exclude quotes, escapes
        // and non-printable bytes. Lines are zero-based Tree-sitter rows.
        out+=R"({"name":")"+h.name+R"(","signature":")"+h.signature+
             R"(","filePath":")"+root+"/"+h.path+R"(","startLine":)"+std::to_string(h.start)+
             R"(,"endLine":)"+std::to_string(h.end)+R"(,"anchor":")"+h.anchor+
             R"(","fanIn":0,"fanOut":0})";
        if (out.size()>65536) return {};
    }
    return out+"]}";
}
}
