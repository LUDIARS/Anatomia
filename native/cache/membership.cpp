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

// Recognize only the observed anchored path forms. Never execute regex
// supplied by a repository, or interpret metacharacters as literal filenames.
bool pattern(MembershipFilter& f,string_view path) {
    constexpr string_view prefix="(^|/)", direct="/[^/]+$", subtree="/(?:.*/)?[^/]+$";
    if (path.starts_with(prefix)) {
        path.remove_prefix(prefix.size());
        f.recursive=path.ends_with(subtree);
        if (!f.recursive && !path.ends_with(direct)) return false;
        path.remove_suffix(f.recursive ? subtree.size() : direct.size());
        if (!literal(path)) return false;
        f.directory_suffix=path;
        return true;
    }
    if (!path.starts_with('^') || !path.ends_with("[.]cpp$")) return false;
    path.remove_prefix(1);
    path.remove_suffix(7);
    if (!literal(path)) return false;
    f.exact_path=string(path)+".cpp";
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

std::optional<bool> Membership::owns(string_view relative,string_view absolute,string_view name) const {
    for (const auto& f:filters) {
        if (!f.exact_name.empty() && f.exact_name!=name) continue;
        if (!f.exact_path.empty()) {
            if (relative==f.exact_path) return true;
        } else if (f.recursive) {
            // The input is a validated relative file path. A complete directory
            // component followed by any nonempty filename is sufficient.
            const string marker="/"+f.directory_suffix+"/";
            if (("/"+string(relative)).contains(marker)) return true;
            if (absolute.contains(marker)) return std::nullopt;
        } else {
            auto parent=absolute.substr(0,absolute.rfind('/'));
            if (parent.ends_with("/"+f.directory_suffix)) return true;
        }
    }
    return false;
}
}
