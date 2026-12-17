#pragma once
#include "../cache/record.hpp"
#include <chrono>
#include <optional>
#include <set>
#include <vector>

namespace anatomia::mcp {
struct Registry {
    std::string selected, bound, response;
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
inline std::optional<Registry> parse_registry(std::string_view bytes,const std::string& cwd) {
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
        string id,name,path,date;
        if (ids.size()>=64 || !in.take('{') || !field("id",id) || !in.take(',') ||
            !field("name",name) || !in.take(',') || !field("rootPath",path) ||
            !in.take(',') || !field("addedAt",date) || !in.take('}') ||
            !detail::timestamp(date) || name.size()>256 || name.find_first_not_of(' ')==string::npos ||
            id.size()>128 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_")!=string::npos ||
            id.find_first_of("abcdefghijklmnopqrstuvwxyz0123456789")!=0 ||
            !ids.insert(id).second || !paths.insert(path).second || !path.starts_with(cwd+"/")) return {};
        auto leaf=path.substr(cwd.size()+1);
        if (leaf.empty() || leaf.front()=='.' || leaf=="cache" ||
            leaf.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_")!=string::npos ||
            (leaf=="anatomia" && id=="default" && name=="default")) return {};
        if (leaf=="repo") out.bound=id;
        if (!out.roots.empty()) out.response+=',';
        out.roots.push_back(leaf);
        out.response+="{\"id\":\""+id+"\",\"name\":\""+name+"\",\"rootPath\":\""+path+
                      "\",\"addedAt\":\""+date+"\"}";
    } while (in.take(','));
    if (!in.take(']') || !in.take('}') || !in.end() || !ids.contains(out.selected) || out.bound.empty()) return {};
    out.response+="],\"selected\":\""+out.selected+"\"}";
    return out;
}
}
