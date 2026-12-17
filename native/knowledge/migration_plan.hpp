#pragma once
#include "scene_replay.hpp"
#include "../dag/hash.hpp"
#include <map>

namespace anatomia::knowledge {
// A complete capture by the launcher. All four other legacy sources must
// have been checked and found absent. No apply capability.
using DomainFiles=std::map<std::string,std::string>;
struct PlanSource : SceneSource {
    virtual std::optional<DomainFiles> legacy()=0;
};

namespace migration {
using std::string;
using std::string_view;
inline bool plain(string_view s) {
    for (unsigned char c:s) if (c<32 || c>126 || c=='"' || c=='\\') return false;
    return !s.empty();
}
inline string q(string_view s) {return "\""+string(s)+"\"";}
inline std::optional<string> plan(const Generation& generation,const DomainFiles& files) {
    if (generation.project!="demo" || files.empty() || files.size()>16) return {};
    std::map<string,std::pair<string,string>> domains;
    string combined;
    for (const auto& [file,bytes]:files) {
        constexpr string_view prefix=R"({"name":")",middle=R"(","description":")",
            suffix=R"(","presetRules":[],"templateRules":[]})";
        if (file.size()<=5 || file.size()>64 || !file.ends_with(".json") ||
            file.substr(0,file.size()-5).find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=string::npos ||
            bytes.size()>4096 || !bytes.starts_with(prefix)) return {};
        string_view rest(bytes);
        rest.remove_prefix(prefix.size());
        auto pos=rest.find(middle);
        if (!pos || pos>48) return {};
        string name(rest.substr(0,pos));
        if (name.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=string::npos) return {};
        rest.remove_prefix(pos+middle.size());
        if (!rest.ends_with(suffix)) return {};
        rest.remove_suffix(suffix.size());
        if (!plain(rest) || !domains.emplace(name,std::pair{string(rest),"spec/data/ontology/"+file}).second) return {};
        if (!combined.empty()) combined+='\n';
        combined+=bytes;
    }
    auto hash=dag::sha256_hex(combined);
    if (!hash) return {};
    string inventory="[",canonical="[";
    auto artifact=[&](string kind,string path,bool exists=false) {
        if (inventory.size()>1) {inventory+=',';canonical+=',';}
        const string content=exists?q("sha256:"+*hash):"null";
        const string count=std::to_string(exists?files.size():0);
        const string flag=exists?"true":"false";
        inventory+=R"({"kind":)"+q(kind)+R"(,"path":)"+q(path)+R"(,"exists":)"+flag+
            R"(,"recordCount":)"+count+R"(,"contentHash":)"+content+"}";
        canonical+=R"({"contentHash":)"+content+R"(,"exists":)"+flag+R"(,"kind":)"+q(kind)+
            R"(,"path":)"+q(path)+R"(,"recordCount":)"+count+"}";
    };
    artifact("editable-domain",".anatomia/domains");
    artifact("domain-def","spec/data/ontology",true);
    artifact("taxonomy","spec/data/demo.taxonomy.json");
    artifact("screens","spec/data/demo.screens.json");
    artifact("manual-scenes","spec/data/demo.scenes.json");
    auto digest=dag::sha256_hex(canonical+"]");
    if (!digest) return {};
    const auto source=q("sha256:"+*digest),head=q(generation.head);
    auto tx=dag::sha256_hex(R"({"expectedHead":)"+head+R"(,"sourceFingerprint":)"+source+"}");
    if (!tx) return {};
    string operations;
    for (const auto& [name,definition]:domains) {
        const auto& [description,path]=definition;
        const auto sources="["+q(path)+"]";
        auto id=dag::sha256_hex(name);
        auto content=dag::sha256_hex(R"({"description":)"+q(description)+R"(,"name":)"+q(name)+R"(,"sources":)"+sources+"}");
        if (!id || !content) return {};
        if (!operations.empty()) operations+=',';
        operations+=R"({"op":"upsert-node","record":{"id":"domain:demo/)"+name+"-"+id->substr(0,12)+
            R"(","kind":"domain","aliases":[)"+q(name)+R"(],"revision":{"sourceRevision":)"+source+
            R"(,"contentFingerprint":"sha256:)"+*content+R"("},"data":{"name":)"+q(name)+
            R"(,"purpose":)"+q(description)+R"(,"responsibilities":[],"boundary":{"inScope":[],"outOfScope":[]},)"
            R"("assignable":true,"migrationSources":)"+sources+"}}}";
    }
    return R"({"schemaVersion":1,"projectId":"demo","expectedHead":)"+head+
        R"(,"sourceFingerprint":)"+source+R"(,"inventory":)"+inventory+
        R"(],"transactionDraft":{"transactionId":"tx:migration/)"+tx->substr(0,24)+
        R"(","analysisSnapshotId":"migration:sha256:)"+*digest+R"(","sourceRevisions":{"legacy":)"+source+
        R"(,"spec":null,"code":null,"trace":null},"origin":"migration","operations":[)"+operations+
        R"(],"provenance":{"proposalIds":[],"approval":{"kind":"migration","reviewRef":null},"generatorSchema":1}},)"
        R"("annotationWrites":[],"conflicts":[],"warnings":[],"canApply":true,"originalsRetained":true})";
}
}
}
