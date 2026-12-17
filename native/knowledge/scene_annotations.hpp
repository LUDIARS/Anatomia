#pragma once
#include "scene_replay.hpp"
#include <map>
#include <openssl/asn1.h>

namespace anatomia::knowledge {
using AnnotationFiles=std::map<std::string,std::string>;
struct AnnotatedSource : SceneSource {
    // A confirmed empty directory and an unavailable inventory differ.
    virtual std::optional<AnnotationFiles> annotations()=0;
};

namespace annotations {
// A strict, quoted subset of the OKF front matter. Never interpret body text
// or let annotation fields replace canonical fields.
inline std::optional<std::map<std::string,std::string>> parse(const AnnotationFiles& files) {
    using std::string;
    using std::string_view;
    std::map<string,string> result;
    if (files.size()>16) return {};
    for (const auto& [file,bytes]:files) {
        if (bytes.size()>4096 || file.size()>64 || file.size()<=3 || !file.ends_with(".md") ||
            file.substr(0,file.size()-3).find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_")!=string::npos)
            return {};
        string_view rest(bytes);
        auto take=[&](string_view prefix) {
            if (!rest.starts_with(prefix)) return false;
            rest.remove_prefix(prefix.size());
            return true;
        };
        auto field=[&](string_view key,string& out) {
            if (!take(key) || !take(": \"")) return false;
            const auto n=rest.find('"');
            if (!n || n>512) return false;
            auto value=rest.substr(0,n);
            while (!value.empty()) {
                unsigned long code{};
                const auto len=UTF8_getc(reinterpret_cast<const unsigned char*>(value.data()),
                                         static_cast<int>(value.size()),&code);
                if (len<=0 || code<32 || code=='\\' || code==127 || code>0x10ffff ||
                    (code>=0xd800 && code<=0xdfff)) return false;
                value.remove_prefix(len);
            }
            out=rest.substr(0,n);
            rest.remove_prefix(n);
            return take("\"\n");
        };
        string title,id,label,description,note;
        if (!take("---\ntype: data\n") || !field("title",title) ||
            !take("service: \"demo\"\nx-anatomia:\n  kind: scene-annotation\n") ||
            !field("  scene-id",id) || !field("  label",label)) return {};
        if (rest.starts_with("  description:") && !field("  description",description)) return {};
        if (rest.starts_with("  review-note:") && !field("  review-note",note)) return {};
        if (rest!="---\n\n# Scene display annotation\n") return {};
        string json=R"({"sceneId":")"+id+R"(","label":")"+label+"\"";
        if (!description.empty()) json+=R"(,"description":")"+description+"\"";
        if (!note.empty()) json+=R"(,"reviewNote":")"+note+"\"";
        if (!result.emplace(id,json+"}").second) return {};
    }
    return result;
}
}
}
