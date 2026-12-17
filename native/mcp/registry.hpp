#pragma once
#include "../cache/record.hpp"
#include <chrono>
#include <optional>
#include <set>
#include <vector>

namespace anatomia::mcp {
struct Registry {
    std::string selected, bound, response, leaf, list_text;
    bool has_spec=false,auto_spec=false;
    bool explicit_ontology=false,stamp_spec=false;
    std::string ontology="spec/domains";
    std::vector<std::string> roots;
};

namespace detail {
inline bool timestamp(std::string_view s) {
    if (s.size()!=24) return false;
    constexpr std::string_view format="0000-00-00T00:00:00.000Z";
    for (unsigned i=0;i<s.size();++i)
        if (format[i]=='0' ? s[i]<'0'||s[i]>'9' : s[i]!=format[i]) return false;
    auto two=[&](unsigned i){return unsigned((s[i]-'0')*10+s[i+1]-'0');};
    using namespace std::chrono;
    return year_month_day{year(int(two(0)*100+two(2))),month(two(5)),day(two(8))}.ok()
        && two(11)<24 && two(14)<60 && two(17)<60;
}
}

// Strict version-1 saveRegistry subset. IDs are opaque persisted keys, never
// looked up by display name. No migration, inferred selection or partial list.
inline std::optional<Registry> parse_registry(std::string_view bytes,const std::string& cwd,
                                              std::string_view requested) {
    using std::string;
    cache::detail::Record in{bytes};
    auto key=[&](std::string_view expected){
        string field;
        return in.text(field) && field==expected && in.take(':');
    };
    auto field=[&](std::string_view name,string& value){
        if (!key(name) || !in.text(value) || value.empty()) return false;
        for (unsigned char c:value) if (c<32 || c>=127 || c=='"' || c=='\\') return false;
        return true;
    };
    Registry out;
    if (!in.take('{') || !key("version") || !in.take('1') || !in.take(',') ||
        !field("selected",out.selected) || !in.take(',') || !key("projects") || !in.take('[')) return {};
    std::set<string> ids,paths;
    out.response=R"({"projects":[)";
    do {
        string id,name,path;
        if (ids.size()>=64 || !in.take('{') || !field("id",id) || !in.take(',') ||
            !field("name",name) || !in.take(',') || !field("rootPath",path) ||
            name.size()>256 || name.find_first_not_of(' ')==string::npos ||
            id.size()>128 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_")!=string::npos ||
            id.find_first_of("abcdefghijklmnopqrstuvwxyz0123456789")!=0 ||
            !ids.insert(id).second || !paths.insert(path).second || !path.starts_with(cwd+"/")) return {};
        auto leaf=path.substr(cwd.size()+1);
        if (leaf.empty() || leaf.front()=='.' || leaf=="cache" ||
            leaf.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_")!=string::npos ||
            (leaf=="anatomia" && id=="default" && name=="default")) return {};
        // Registry.update can append fields after addedAt. Keep wire order.
        std::set<string> seen;
        bool automatic=false;
        string suffix,ontology="spec/domains";
        while (in.take(',')) {
            string k,v;
            if (!in.text(k) || !seen.insert(k).second || !in.take(':')) return {};
            suffix+=",\""+k+"\":";
            if (k=="languages") {
                std::set<string> langs;
                if (!in.take('[')) return {};
                suffix+='[';
                do {
                    string lang;
                    if (!in.text(lang) || (lang!="cpp" && lang!="typescript" && lang!="tsx" && lang!="c_sharp")
                        || !langs.insert(lang).second) return {};
                    if (langs.size()>1) suffix+=',';
                    suffix+='"'+lang+'"';
                } while (in.take(','));
                if (!in.take(']')) return {};
                suffix+=']';
            } else if (k=="specDirs") {
                if (!in.take('[') || !in.text(v) || v!=path+"/spec" || !in.take(']')) return {};
                suffix+="[\""+v+"\"]";
            } else if (k=="specDirsAuto") {
                in.space();
                if (in.rest.starts_with("true")) {in.rest.remove_prefix(4);suffix+="true";automatic=true;}
                else if (in.rest.starts_with("false")) {in.rest.remove_prefix(5);suffix+="false";}
                else return {};
            } else {
                if (!in.text(v)) return {};
                if (k=="addedAt") {
                    if (!detail::timestamp(v)) return {};
                } else if (k=="ontologyDir") {
                    if (v!=path+"/spec/domains" && v!=path+"/spec/ontology") return {};
                    ontology=v.substr(path.size()+1);
                } else if (k!="knowledgeWriteRoot" || v!=path+"/spec") return {};
                suffix+='"'+v+'"';
            }
        }
        if (!in.take('}') || !seen.contains("addedAt") ||
            (seen.contains("specDirsAuto") && !seen.contains("specDirs"))) return {};
        if (requested.empty() ? leaf=="repo" : id==requested) {
            out.has_spec=seen.contains("specDirs");
            out.auto_spec=automatic;
            out.bound=id;
            out.leaf=leaf;
            out.ontology=ontology;
            out.explicit_ontology=seen.contains("ontologyDir");
            out.stamp_spec=seen.contains("specDirs") || seen.contains("knowledgeWriteRoot");
        }
        if (!out.roots.empty()) {out.response+=',';out.list_text+='\n';}
        out.list_text+=(id==out.selected?"* ":"  ")+id+"\t"+name+"\t"+path;
        out.roots.push_back(leaf);
        out.response+="{\"id\":\""+id+"\",\"name\":\""+name+"\",\"rootPath\":\""+path+
                      "\""+suffix+"}";
    } while (in.take(','));
    if (!in.take(']') || !in.take('}') || !in.end() || !ids.contains(out.selected) || out.bound.empty()) return {};
    out.response+="],\"selected\":\""+out.selected+"\"}";
    return out;
}
}
