#pragma once
#include "isolated.hpp"
#include <algorithm>
#include <tuple>
#include <set>

namespace anatomia::mcp {
inline std::optional<std::string> find_symbols(const std::vector<dag::ScopedSource>& scope,
    const std::vector<cache::Membership>& definitions,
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
    using Indices=std::vector<std::size_t>;
    struct Hit {
        string path,name,signature,anchor;
        std::uint32_t start,end;
        std::vector<string> calls;
        Indices incoming,outgoing;
    };
    // Mirror the registered analysis inventory limits. Direct calls are
    // search evidence only and cannot enter ProjectAnalysis or its cards.
    if (scope.empty() || scope.size()>64 || definitions.empty() || definitions.size()>64) return {};
    std::set<string> domains,ids;
    for (const auto& d:definitions) if (!domains.insert(d.domain).second) return {};
    std::vector<Hit> nodes;
    for (const auto& file:scope) {
        if (file.path.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789./")!=string::npos ||
            !file.bytes.ends_with('\n') || file.bytes.size()>65536 ||
            std::ranges::count(file.bytes,'\n')>32) return {};
        auto graph=dag::graph_unit(file.bytes,file.path);
        if (!graph) return {};
        const auto& unit=graph->located;
        for (std::size_t i=0;i<unit.functions.size();++i) {
            const auto& fn=unit.functions[i];
            const auto& name=fn.normalized.name;
            if ((i && fn.start_line==unit.functions[i-1].start_line) ||
                fn.signature_text.find_first_of("\t\n\r")!=string::npos ||
                !ids.insert(fn.anchors.id).second) return {};
            for (const auto& d:definitions)
                if (!d.owns(file.path,root+"/"+file.path,name).has_value()) return {};
            nodes.push_back({file.path,name,fn.signature_text,fn.anchors.id,fn.start_line,
                             unit.ends[i],std::move(graph->calls[i]),{},{}});
        }
    }
    std::ranges::sort(nodes,{},[](const Hit& h){return std::tie(h.path,h.start);});
    // Locality resolves a same-file target first. Reject any remaining
    // ambiguity or missing definition before serving even an empty query.
    for (std::size_t i=0;i<nodes.size();++i) {
        auto& from=nodes[i];
        for (const auto& call:from.calls) {
            Indices targets;
            for (std::size_t j=0;j<nodes.size();++j) {
                if (nodes[j].name!=call) continue;
                if (nodes[j].path==from.path) {targets={j};break;}
                targets.push_back(j);
            }
            if (targets.size()!=1) return {};
            const auto j=targets.front();
            if (!nodes[j].signature.starts_with("int "+call+"(int ") ||
                nodes[j].signature.contains(',')) return {};
            if (std::ranges::find(from.outgoing,j)!=from.outgoing.end()) continue;
            from.outgoing.push_back(j);
            nodes[j].incoming.push_back(i);
        }
    }
    const bool anchor=query.name.size()==16 &&
        query.name.find_first_not_of("0123456789abcdefABCDEF")==string_view::npos;
    Indices exact,partial;
    for (std::size_t i=0;i<nodes.size();++i) {
        const auto& h=nodes[i];
        if (anchor && query.operation!="anatomia.find") {
            if (h.anchor==query.name) exact.push_back(i);
            continue;
        }
        const auto key=lower(h.name);
        if (query.mode=="prefix" ? !key.starts_with(needle) : !key.contains(needle)) continue;
        (query.mode=="exact" && h.name==query.name ? exact : partial).push_back(i);
    }
    auto hits=exact.empty() ? partial : exact;
    if (query.operation=="anatomia.impact") {
        if (!anchor) return {};
        // Node reachable(): preserve outgoing discovery order, exclude seed.
        std::set<std::size_t> visited(hits.begin(),hits.end());
        string out=R"({"anchors":[)";
        for (std::size_t i=0;i<hits.size();++i) {
            for (auto j:nodes[hits[i]].outgoing) if (visited.insert(j).second) {
                if (hits.size()>1) out+=',';
                out+='"'+nodes[j].anchor+'"';
                hits.push_back(j);
            }
        }
        return out+"]}";
    }
    if (query.operation!="anatomia.find") {
        std::set<std::size_t> adjacent;
        for (auto i:hits) {
            const auto& edges=query.operation=="anatomia.callers" ? nodes[i].incoming : nodes[i].outgoing;
            adjacent.insert(edges.begin(),edges.end());
        }
        hits.assign(adjacent.begin(),adjacent.end());
    }
    string out=R"({"hits":[)";
    for (std::size_t i=0;i<hits.size() && i<query.limit;++i) {
        const auto& h=nodes[hits[i]];
        if (i) out+=',';
        // Registry and the strict C++ source gate exclude quotes, escapes
        // and non-printable bytes. Lines are zero-based Tree-sitter rows.
        out+=R"({"name":")"+h.name+R"(","signature":")"+h.signature+
             R"(","filePath":")"+root+"/"+h.path+R"(","startLine":)"+std::to_string(h.start)+
             R"(,"endLine":)"+std::to_string(h.end)+R"(,"anchor":")"+h.anchor+
             R"(","fanIn":)"+std::to_string(h.incoming.size())+
             R"(,"fanOut":)"+std::to_string(h.outgoing.size())+"}";
        if (out.size()>65536) return {};
    }
    return out+"]}";
}
}
