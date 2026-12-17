#include "target.hpp"
#include <charconv>
#include <optional>
#include <openssl/evp.h>

namespace anatomia::dag {
namespace {
using std::string_view;

// Git object IDs are consistency checks, never source authentication.
bool blob_matches(string_view bytes,string_view expected) {
    if (expected.size()<7 || expected.size()>40) return false;
    auto blob="blob "+std::to_string(bytes.size());
    blob.push_back('\0');
    blob+=bytes;
    unsigned char digest[EVP_MAX_MD_SIZE];
    std::size_t n=0;
    if (EVP_Q_digest(nullptr,"SHA1",nullptr,blob.data(),blob.size(),digest,&n)!=1 || n!=20)
        return false;
    constexpr char hex[]="0123456789abcdef";
    for (std::size_t i=0;i<expected.size();++i)
        if (expected[i]!=hex[(digest[i/2]>>(i%2?0:4))&15]) return false;
    return true;
}

bool parse_range(string_view range,std::size_t& start,std::size_t& count) {
    auto number=[](string_view digits,std::size_t& n) {
        if (digits.empty() || digits.front()=='0') return false;
        const auto end=digits.data()+digits.size();
        auto parsed=std::from_chars(digits.data(),end,n);
        return parsed.ec==std::errc{} && parsed.ptr==end && n<=32;
    };
    const auto comma=range.find(',');
    count=1;
    return number(range.substr(0,comma),start) &&
           (comma==range.npos || number(range.substr(comma+1),count));
}
}

bool staged_blob(string_view bytes,string_view id) {
    return id.size()==40 && blob_matches(bytes,id);
}

std::expected<CheckedHunks,TargetError>
resolve_hunks(std::span<const ScopedSource> scope, string_view patch, DiffFormat format) {
    constexpr auto unsupported=std::unexpected(TargetError::unsupported);
    if (patch.size()>4096) return unsupported;
    std::vector<string_view> lines;
    while (!patch.empty()) {
        auto end=patch.find('\n');
        if (end==patch.npos) return unsupported;
        auto line=patch.substr(0,end);
        patch.remove_prefix(end+1);
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.empty() || line.find_first_of("\r\0",0,2)!=line.npos) return unsupported;
        lines.push_back(line);
    }
    const bool indexed=format==DiffFormat::git_index;
    string_view old_id,new_id;
    if (indexed) {
        if (lines.size()<7 || !lines[1].starts_with("index ") || !lines[1].ends_with(" 100644"))
            return unsupported;
        const auto ids=lines[1].substr(6,lines[1].size()-13);
        const auto split=ids.find("..");
        if (split==ids.npos) return unsupported;
        old_id=ids.substr(0,split);
        new_id=ids.substr(split+2);
        lines.erase(lines.begin()+1);
    }
    if (lines.size()<6 || !lines[1].starts_with("--- a/") || !lines[2].starts_with("+++ b/"))
        return unsupported;
    const auto target=lines[2].substr(6);
    if (target!=lines[1].substr(6) || !target.ends_with(".cpp") ||
        target.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/_-.")!=target.npos ||
        target.starts_with('/') || target.contains("//") || target.starts_with("./") ||
        target.contains("/./") || target.contains("..")) return unsupported;
    std::optional<std::size_t> selected;
    for (std::size_t i=0;i<scope.size();++i) {
        if (scope[i].path!=target) continue;
        if (selected) return std::unexpected(TargetError::ambiguous);
        selected=i;
    }
    if (!selected) return std::unexpected(TargetError::unknown);
    const auto& file=scope[*selected];
    if (lines[0]!="diff --git a/"+file.path+" b/"+file.path) return unsupported;

    std::vector<string_view> base;
    string_view bytes=file.bytes;
    while (!bytes.empty()) {
        auto end=bytes.find('\n');
        if (end==bytes.npos || base.size()>=32) return unsupported;
        base.push_back(bytes.substr(0,end));
        bytes.remove_prefix(end+1);
    }
    if (indexed && !blob_matches(file.bytes,old_id))
        return std::unexpected(TargetError::stale);
    CheckedHunks result{*selected,{},{},{}};
    std::size_t pos=3,last=0,new_last=0,hunks=0;
    while (pos<lines.size()) {
        auto header=lines[pos++];
        if (++hunks>4 || !header.starts_with("@@ -") || !header.ends_with(" @@") ||
            header.size()<10) return unsupported;
        header.remove_prefix(4);
        header.remove_suffix(3);
        const auto split=header.find(" +");
        std::size_t start=0,count=0,next=0,length=0;
        if (split==header.npos || !parse_range(header.substr(0,split),start,count) ||
            !parse_range(header.substr(split+2),next,length) || start<=last || next<=new_last ||
            start-last!=next-new_last || start+count-1>base.size() || next+length-1>32)
            return unsupported;
        if (indexed)
            for (auto i=last;i<start-1;++i) result.after_file.append(base[i]).push_back('\n');
        last=start+count-1;
        new_last=next+length-1;
        // Equal-length edits inside a complete multiline definition use
        // the same image checks as additions/deletions. Retain the compact
        // single-line replacement contract for all other equal ranges.
        if (indexed || count!=length || base[start-1].ends_with(" {")) {
            if (!result.postimage.empty()) return unsupported;
            LineDelta delta{start,false,{},{}};
            std::size_t row=start,written=0;
            bool context=false,removed=false,added=false;
            bool adding=false;
            while (row<=last || written<length) {
                if (pos==lines.size()) return unsupported;
                const auto line=lines[pos++];
                context=line.front()==' ';
                const auto text=line.substr(1);
                if (context) adding=false;
                else {
                    // Within a change group unified diffs list the old
                    // lines before the new ones. Never edit a delimiter.
                    if (!indexed && (row==start || !text.starts_with("  ") ||
                        text.find_first_of("{}")!=text.npos)) return unsupported;
                    if (line.front()=='+') {
                        added=true;
                        adding=true;
                    } else if (line.front()=='-' && !adding) removed=true;
                    else return unsupported;
                }
                if (line.front()!='+') {
                    if (row>last || text!=base[row-1]) return std::unexpected(TargetError::stale);
                    ++row;
                    delta.before.append(text).push_back('\n');
                }
                if (line.front()!='-') {
                    if (++written>length) return unsupported;
                    delta.after.append(text).push_back('\n');
                }
            }
            if ((!indexed && !context) || (!removed && !added)) return unsupported;
            delta.mixed=removed && added;
            if (!indexed && delta.mixed && (!base[start-1].ends_with(" {") || base[last-1]!="}"))
                return unsupported;
            if (indexed) result.after_file+=delta.after;
            result.deltas.push_back(std::move(delta));
            continue;
        }
        if (!result.deltas.empty() || header.substr(0,split)!=header.substr(split+2)) return unsupported;
        bool replaced=false;
        for (auto row=start;row<=last;++row) {
            if (pos==lines.size()) return unsupported;
            auto line=lines[pos++];
            const bool change=line.front()=='-';
            if ((!change && line.front()!=' ') || (change && replaced)) return unsupported;
            if (line.substr(1)!=base[row-1]) return std::unexpected(TargetError::stale);
            if (change) {
                if (pos==lines.size() || lines[pos].front()!='+') return unsupported;
                line=lines[pos++];
                if (line.substr(1)==base[row-1]) return std::unexpected(TargetError::unchanged);
                replaced=true;
            }
            result.postimage.push_back({row,std::string(line.substr(1)),change});
        }
        if (!replaced) return unsupported;
    }
    if (base.size()-last+new_last>32) return unsupported;
    if (indexed) {
        for (auto i=last;i<base.size();++i) result.after_file.append(base[i]).push_back('\n');
        if (!blob_matches(result.after_file,new_id)) return std::unexpected(TargetError::stale);
    }
    if (result.deltas.empty() && hunks==1 && (base.size()!=1 || lines[3]!="@@ -1 +1 @@")) return unsupported;
    return result;
}

std::expected<std::vector<CheckedHunks>,TargetError>
resolve_change(std::span<const ScopedSource> scope,string_view patch,DiffFormat format) {
    if (patch.empty() || patch.size()>4096) return std::unexpected(TargetError::unsupported);
    std::vector<CheckedHunks> result;
    while (!patch.empty()) {
        if (result.size()==3) return std::unexpected(TargetError::unsupported);
        const auto next=patch.find("\ndiff --git ");
        const auto length=next==patch.npos ? patch.size() : next+1;
        auto section=resolve_hunks(scope,patch.substr(0,length),format);
        if (!section) return std::unexpected(section.error());
        for (const auto& prior:result)
            if (section->index==prior.index) return std::unexpected(TargetError::ambiguous);
        result.push_back(std::move(*section));
        patch.remove_prefix(length);
    }
    return result;
}

std::expected<Replacement,TargetError>
resolve_replacement(std::span<const ScopedSource> scope,string_view patch) {
    auto result=resolve_hunks(scope,patch);
    if (!result) return std::unexpected(result.error());
    if (result->postimage.size()!=1) return std::unexpected(TargetError::unsupported);
    return Replacement{result->index,std::move(result->postimage.front().text)};
}
}
