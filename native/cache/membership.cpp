#include "membership.hpp"
#include "record.hpp"
#include <set>

namespace anatomia::cache {
using std::string;
using std::string_view;

bool safe_relative(string_view path) {
    return !path.empty() && path.size()<=512 && !path.starts_with('/') &&
        !path.ends_with('/') && !path.contains("//") && !path.contains("..") &&
        !path.starts_with("./") && !path.contains("/./") && !path.ends_with("/.") &&
        path!="." && path.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/_-.")==path.npos;
}

namespace {
using detail::Record;
bool literal(string_view text) {
    return safe_relative(text) && !text.contains('.');
}

// Compile the anchored forms used in spec/domains. No regex engine.
using Form=MembershipFilter::Form;
bool stem(string_view value) {
    return literal(value) && !value.contains('/');
}

bool root_pattern(MembershipFilter& f,string_view path) {
    constexpr string_view direct="/[^/]+", extension=R"(/[^/]+\.mjs)";
    if (path.ends_with(direct) || path.ends_with(extension)) {
        const bool ext=path.ends_with(extension);
        path.remove_suffix(ext ? extension.size() : direct.size());
        if (!literal(path)) return false;
        f.form=ext ? Form::root_mjs : Form::root_child;
        f.path=path;
        return true;
    }
    f.form=Form::exact;
    if (path.ends_with("[.]cpp")) {
        path.remove_suffix(6);
        if (!literal(path)) return false;
        f.path=string(path)+".cpp";
        return true;
    }
    // Root-anchored filenames use escaped literal dots, including multiple
    // dots in vitest.config.ts. Never treat an unescaped dot as a literal.
    if (!path.ends_with(R"(\.ts)") && !path.ends_with(R"(\.mjs)")) return false;
    const auto slash=path.rfind('/');
    if (slash!=path.npos) {
        if (!literal(path.substr(0,slash))) return false;
        f.path=path.substr(0,slash+1);
        path.remove_prefix(slash+1);
    }
    for (;;) {
        const auto pos=path.find(R"(\.)");
        if (!stem(path.substr(0,pos))) return false;
        f.path+=path.substr(0,pos);
        if (pos==path.npos) return safe_relative(f.path);
        f.path+='.';
        path.remove_prefix(pos+2);
    }
}

bool pattern(MembershipFilter& f,string_view path) {
    constexpr string_view prefix="(^|/)", direct="/[^/]+", subtree="/(?:.*/)?[^/]+";
    if (path.size()>544 || !path.ends_with('$')) return false;
    path.remove_suffix(1);
    if (path.starts_with('^')) return root_pattern(f,path.substr(1));
    if (!path.starts_with(prefix)) return false;
    path.remove_prefix(prefix.size());
    if (path.ends_with(subtree) || path.ends_with(direct)) {
        const bool recursive=path.ends_with(subtree);
        path.remove_suffix(recursive ? subtree.size() : direct.size());
        if (!literal(path)) return false;
        f.path=path;
        f.form=recursive ? Form::subtree : Form::child;
        return true;
    }
    // These three definitions use a bare wildcard before "mjs".
    if (!path.ends_with(".mjs")) return false;
    path.remove_suffix(4);
    constexpr string_view any="/[^/]+";
    if (path.ends_with(any)) {
        path.remove_suffix(any.size());
        if (!literal(path)) return false;
        f.form=Form::any_stem;
        f.path=path;
        return true;
    }
    const auto slash=path.rfind('/');
    if (slash==path.npos || !literal(path.substr(0,slash))) return false;
    f.path=path.substr(0,slash);
    f.form=Form::named_stem;
    const auto names=path.substr(slash+1);
    if (stem(names)) {
        f.first=names;
        return true;
    }
    if (!names.starts_with('(') || !names.ends_with(')')) return false;
    auto pair=names.substr(1,names.size()-2);
    const auto bar=pair.find('|');
    if (bar==pair.npos || !stem(pair.substr(0,bar)) || !stem(pair.substr(bar+1))) return false;
    f.first=pair.substr(0,bar);
    f.second=pair.substr(bar+1);
    return true;
}

bool filter(Record& r, MembershipFilter& f) {
    if (!r.take('{')) return false;
    std::set<string> seen;
    do {
        string key,value;
        if (!r.text(key) || !seen.insert(key).second || !r.take(':') || !r.text(value)) return false;
        if (key=="pathPattern") {
            if (!pattern(f,value)) return false;
        } else if (key=="namePattern") {
            if (!value.starts_with('^') || !value.ends_with('$') || value.size()<3) return false;
            f.exact_name=value.substr(1,value.size()-2);
            if (f.exact_name.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=string::npos) return false;
        } else return false;
    } while (r.take(','));
    return r.take('}') && seen.contains("pathPattern");
}
}

std::optional<Membership> parse_membership(string_view json) {
    if (json.size()>65536) return {};
    Record r{json};
    Membership d;
    std::set<string> seen;
    if (!r.take('{')) return {};
    do {
        string key;
        if (!r.text(key) || !seen.insert(key).second || !r.take(':')) return {};
        if (key=="name") {
            if (!r.text(d.domain) || d.domain.empty() || d.domain.size()>128 ||
                d.domain=="unassigned" || d.domain.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=string::npos)
                return {};
        } else if (key=="description" || key=="cardTemplate") {
            string value;
            if (!r.text(value)) return {};
        } else if (key=="membership") {
            if (!r.take('[')) return {};
            do {
                if (d.filters.size()>=128 || !filter(r,d.filters.emplace_back())) return {};
            } while (r.take(','));
            if (!r.take(']')) return {};
        } else if (key=="presetRules" || key=="templateRules") {
            if (!r.take('[') || !r.take(']')) return {};
        } else if (key=="specRefs") {
            if (!r.take('[')) return {};
            if (!r.take(']')) {
                do {string ref; if (!r.text(ref)) return {};} while (r.take(','));
                if (!r.take(']')) return {};
            }
        } else return {};
    } while (r.take(','));
    for (auto field:{"name","description","presetRules","templateRules","membership"})
        if (!seen.contains(field)) return {};
    if (!r.take('}') || !r.end()) return {};
    return d;
}

namespace {
bool path_match(const MembershipFilter& f,string_view relative) {
    if (f.form==Form::exact) return relative==f.path;
    if (f.form==Form::subtree) return ("/"+string(relative)).contains("/"+f.path+"/");
    const bool wildcard=f.form==Form::any_stem || f.form==Form::named_stem;
    if (wildcard) {
        // On validated ASCII paths ECMAScript '.' consumes one character,
        // including a slash. Remove it before splitting directory and stem.
        if (!relative.ends_with("mjs") || relative.size()<5) return false;
        relative.remove_suffix(4);
    }
    const auto slash=relative.rfind('/');
    if (slash==relative.npos || slash+1==relative.size()) return false;
    const auto parent=relative.substr(0,slash), file=relative.substr(slash+1);
    if (f.form==Form::root_child) return parent==f.path;
    if (f.form==Form::root_mjs) return parent==f.path && file.size()>4 && file.ends_with(".mjs");
    if (parent!=f.path && !parent.ends_with("/"+f.path)) return false;
    return f.form!=Form::named_stem || file==f.first || file==f.second;
}
}

std::optional<bool> Membership::owns(string_view relative,string_view absolute,string_view name) const {
    if (!safe_relative(relative)) return std::nullopt;
    bool location_dependent=false;
    for (const auto& f:filters) {
        if (!f.exact_name.empty() && f.exact_name!=name) continue;
        if (path_match(f,relative)) return true;
        if (f.form!=Form::exact && f.form!=Form::root_child && f.form!=Form::root_mjs &&
            path_match(f,absolute)) location_dependent=true;
    }
    if (location_dependent) return std::nullopt;
    return false;
}
}
