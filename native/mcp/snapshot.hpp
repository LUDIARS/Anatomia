#pragma once
#include "registry.hpp"
#include <charconv>

namespace anatomia::mcp {
// Compare only the persisted counts to independently rebuilt evidence.
// No AST, graph or domain-health result is ever recovered from these bytes.
struct RebuiltCounts {
    std::string_view project, fingerprint, merkle;
    std::size_t files, functions;
};

[[nodiscard]] inline bool matches_snapshot_counts(std::string_view bytes,const RebuiltCounts& fresh) {
    using std::string;
    using std::string_view;
    if (bytes.empty() || bytes.size()>65536 || fresh.project.empty() ||
        fresh.fingerprint.size()!=32 || fresh.merkle.size()!=64 || !fresh.files || !fresh.functions ||
        fresh.fingerprint.find_first_not_of("0123456789abcdef")!=string_view::npos ||
        fresh.merkle.find_first_not_of("0123456789abcdef")!=string_view::npos) return false;
    cache::detail::Record in{bytes};
    auto key=[&](string_view k) {
        string name;
        return in.text(name) && name==k && in.take(':');
    };
    auto text=[&](string_view k,string_view expected) {
        string value;
        return key(k) && in.text(value) && value==expected && in.take(',');
    };
    auto count=[&](string_view k,std::optional<std::size_t> expected={}) {
        if (!key(k)) return false;
        in.space();
        auto start=in.rest.data();
        std::size_t n{};
        auto [ptr,err]=std::from_chars(start,start+in.rest.size(),n);
        if (err!=std::errc{} || (ptr-start>1 && *start=='0') || (expected && *expected!=n)) return false;
        in.rest.remove_prefix(ptr-start);
        return in.take(',');
    };
    auto empty_warnings=[&] {return key("warnings") && in.take('[') && in.take(']');};
    auto null_value=[&] {
        in.space();
        if (!in.rest.starts_with("null")) return false;
        in.rest.remove_prefix(4);
        return true;
    };
    // Strict writer order, current v7 only. Unrecognised forms always miss.
    string when;
    return in.take('{') && count("version",7) && text("projectId",fresh.project) &&
        text("fingerprint",fresh.fingerprint) && text("merkleHash",fresh.merkle) &&
        count("fileCount",fresh.files) && count("functionCount",fresh.functions) &&
        key("summary") && in.take('{') && count("files",fresh.files) &&
        count("functions",fresh.functions) && count("nodes") && count("edges") &&
        count("domains") && count("links") && empty_warnings() && in.take(',') &&
        key("domainHealth") && in.take('{') && count("detectedDomains") &&
        count("detectedCuratedDomains") && count("activeDomains") && count("builtinDomains") &&
        key("expectedCuratedDomains") && null_value() && in.take(',') &&
        count("functionCount",fresh.functions) &&
        empty_warnings() && in.take('}') && in.take('}') && in.take(',') &&
        key("analyzedAt") && in.text(when) && detail::timestamp(when) && in.take('}') && in.end();
}
}
