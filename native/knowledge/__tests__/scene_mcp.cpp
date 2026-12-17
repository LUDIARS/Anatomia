#include "../scene_mcp.hpp"
#include "../scene_annotations.hpp"
#include "../migration_plan.hpp"
#include <sys/inotify.h>
#include <poll.h>
#include <set>
#include <map>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

namespace {
using namespace anatomia::knowledge;
#include "scenes.inc"
#include "replay.inc"
#include "chain.inc"
#include "revision.inc"

// Only the process launcher chooses the synthetic data. The MCP caller
// cannot inject paths, trusted evidence or a replacement head.
struct Fixture final : SceneSource {
    SceneAuthority authority{"demo",full_log,full_ref.generation.head,full_ref.generation.source_revision,{}};
    Snapshot files = full;
    bool conflict = false, republish=false;
    unsigned inventories=0;
    unsigned observations = 0;
    bool absent=false,returned=false;
    std::expected<std::string,ManifestError> scene_manifest() override {
        if (!absent) return SceneSource::scene_manifest();
        if (returned) absent=false;
        return std::unexpected(ManifestError::absent);
    }

    bool select(std::string_view name) {
        if (name == "full") return true;
        if (name.starts_with("lag")) {
            authority.log+=clear_line;
            authority.committed_head=clear_ref.generation.head;
            if (name=="lag") return true;
            if (name=="lag-absent") absent=true;
            else if (name=="lag-short") files.files.pop_back();
            else if (name=="lag-damaged") files.files.back().bytes+="!";
            else if (name=="lag-inventory") files.ownership_manifest+="!";
            else if (name=="lag-conflict") conflict=true;
            else if (name=="lag-republish") republish=true;
            else if (name=="lag-mixed") files.files.front()=clear_snapshot.files.front();
            else if (name=="lag-log") authority.log.pop_back();
            else if (name=="lag-pin") authority.committed_head=full_ref.generation.head;
            else return false;
            return true;
        }
        if (name.starts_with("absent")) {
            absent=true;
            if (name=="absent") return true;
            if (name=="absent-return") returned=true;
            else if (name=="absent-conflict") conflict=true;
            else if (name=="absent-damaged") files.ownership_manifest+="x";
            else if (name=="absent-page") files.files.pop_back();
            else if (name=="absent-log") authority.log.pop_back();
            else if (name=="absent-change") files.files.back().bytes+="x";
            else return false;
            return true;
        }
        if (name == "clear" || name == "replace" || name == "restore" || name == "old") {
            authority.log += clear_line;
            authority.committed_head = clear_ref.generation.head;
            files = clear_snapshot;
            if (name == "clear") return true;
            authority.log += replace_line;
            authority.committed_head = replace_ref.generation.head;
            files = replace_snapshot;
            if (name == "replace") return true;
            authority.log += restore_line;
            authority.committed_head = restore_ref.generation.head;
            files = name == "old" ? full : restore_snapshot;
        } else if (name == "partial") files = rehashed;
        else if (name == "missing") files.files.pop_back();
        else if (name == "truncated") authority.log.pop_back();
        else if (name == "unsupported") {
            authority.log = unsupported_log;
            authority.committed_head = unsupported_head;
        } else if (name == "unverified") authority.committed_head.clear();
        else if (name == "mismatch") authority.source_revision = edit_code.source_revision;
        else if (name == "conflict") conflict = true;
        else if (name == "edit") {
            authority = {"demo",base_line+literal_line+edit_line,edit_ref.generation.head,
                         edit_code.source_revision,{base_code,literal_code,edit_code}};
            files = edit_snapshot;
        } else return false;
        return true;
    }
    std::optional<SceneAuthority> observe() override {
        if (conflict && ++observations == 2) select("restore");
        return authority;
    }
    std::optional<std::string> artifact(std::string_view path) override {
        if (path=="manifest.json" && republish && ++inventories==2) return clear_snapshot.ownership_manifest;
        if (path == "manifest.json") return files.ownership_manifest;
        for (const auto& f : files.files) if (f.path == path) return f.bytes;
        return std::nullopt;
    }
};
// Private, quiescent, Node-created fixture only. Pin the known full sync
// result at launch and read the actual files afresh on every request.
struct SnapshotFixture final : AnnotatedSource {
    static constexpr auto directory="data/scene-annotations";
    int watcher=inotify_init1(IN_NONBLOCK|IN_CLOEXEC);
    bool present=false;
    ~SnapshotFixture() override {if (watcher>=0) close(watcher);}
    bool start() {
        constexpr auto mask=IN_ATTRIB|IN_CREATE|IN_DELETE|IN_DELETE_SELF|IN_MODIFY|IN_MOVE|
            IN_MOVE_SELF|IN_DONT_FOLLOW|IN_ONLYDIR;
        if (inotify_add_watch(watcher,"data",mask)<0) return false;
        struct stat st{};
        if (lstat(directory,&st)!=0) return errno==ENOENT;
        if (!S_ISDIR(st.st_mode)) return false;
        present=true;
        for (auto path:{directory,"data/domain-map","data/generated","data/generated/anatomia",
                        "data/generated/anatomia/scenes"})
            if (inotify_add_watch(watcher,path,mask)<0) return false;
        return true;
    }
    std::optional<AnnotationFiles> annotations() override try {
        AnnotationFiles files;
        if (present) {
            for (const auto& entry:std::filesystem::directory_iterator(directory)) {
                if (files.size()>=16 || !std::filesystem::is_regular_file(entry.symlink_status()) ||
                    entry.hard_link_count()!=1) return {};
                auto bytes=read(entry.path().string());
                if (!bytes || !files.emplace(entry.path().filename().string(),*bytes).second) return {};
            }
        }
        pollfd state{watcher,POLLIN,0};
        if (poll(&state,1,0)!=0) return {};
        return files;
    } catch (const std::filesystem::filesystem_error&) {return {};}
    std::expected<std::string,ManifestError> scene_manifest() override {
        // Resolve the fixed leaf relative to an already opened fixture directory.
        const int dir=open("data/generated/anatomia",O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
        if (dir<0) return std::unexpected(ManifestError::unavailable);
        struct stat st{};
        const int rc=fstatat(dir,"scene-manifest.json",&st,AT_SYMLINK_NOFOLLOW);
        const int error=errno;
        close(dir);
        if (rc!=0) return std::unexpected(error==ENOENT ? ManifestError::absent : ManifestError::unavailable);
        if (!S_ISREG(st.st_mode)) return std::unexpected(ManifestError::unavailable);
        return SceneSource::scene_manifest();
    }
    std::string pinned_head;
    static std::optional<std::string> read(const std::string& path) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path,ec))) return {};
        std::ifstream in(path,std::ios::binary);
        if (!in) return {};
        std::string bytes(65537,'\0');
        in.read(bytes.data(),bytes.size());
        if (in.bad() || in.gcount()>65536) return {};
        bytes.resize(in.gcount());
        return bytes;
    }
    std::optional<SceneAuthority> observe() override {
        auto log = read("data/domain-map/demo.knowledge.jsonl");
        if (!log) return {};
        return SceneAuthority{"demo",std::move(*log),pinned_head,
                              full_ref.generation.source_revision,{}};
    }
    std::optional<std::string> artifact(std::string_view path) override {
        return read("data/generated/anatomia/"+std::string(path));
    }
};

// Independently captured Node revisions in revision.inc, direct.inc, named.inc, unicode.inc and files.inc.
// Never infer evidence from the projection or evaluate the TypeScript input.
struct CodeFixture final : SceneSource {
    int watcher=inotify_init1(IN_NONBLOCK|IN_CLOEXEC);
    ~CodeFixture() override { if (watcher>=0) close(watcher); }
    SceneAuthority pin;
    std::string source;
    std::map<std::string,std::string> extra_sources;
    static constexpr auto generated="spec/data/generated/anatomia/";
    bool start(std::string_view head,std::string_view revision) try {
        pin.project="demo";
        for (auto [ref,code,bytes]:{
            std::tuple{&base_ref,&base_code,&base_source},
            std::tuple{&literal_ref,&literal_code,&literal_source},
            std::tuple{&edit_ref,&edit_code,&edit_source}}) {
            pin.evidence.push_back(*code);
            if (ref->generation.head!=head || code->source_revision!=revision) continue;
            pin.committed_head=head;
            pin.source_revision=revision;
            source=*bytes;
            break;
        }
        if (source.empty()) {
            struct DirectPin {
                std::string head,revision,source;
                std::vector<CodeEvidence::Input> inputs;
                std::map<std::string,std::string> extra{};
                unsigned scene_start=1,scene_end=1;
            };
            static const DirectPin cases[]={
#include "direct.inc"
#include "named.inc"
#include "unicode.inc"
#include "files.inc"
#include "lines.inc"
            };
            for (const auto& item:cases) {
                if (item.head!=head || item.revision!=revision || item.inputs.empty()) continue;
                const auto& first=item.inputs.front();
                pin.committed_head=head;
                pin.source_revision=revision;
                pin.evidence={{item.revision,first.name,first.anchor,
                               {item.inputs.begin()+1,item.inputs.end()},true,first.path,
                               first.start,first.end,item.scene_start,item.scene_end}};
                extra_sources=item.extra;
                for (const auto& input:item.inputs)
                    if (input.path!="ui/page.ts" && !extra_sources.contains(input.path)) return false;
                source=item.source;
                break;
            }
        }
        if (source.empty()) return false;
        constexpr auto mask=IN_ATTRIB|IN_CREATE|IN_DELETE|IN_DELETE_SELF|IN_MODIFY|
            IN_MOVE|IN_MOVE_SELF|IN_DONT_FOLLOW|IN_ONLYDIR;
        for (auto path:{".","ui","spec","spec/data","spec/data/domain-map","spec/data/generated",
                        "spec/data/generated/anatomia","spec/data/generated/anatomia/scenes"})
            if (inotify_add_watch(watcher,path,mask)<0) return false;
        std::set<std::string> allowed{"ui","ui/page.ts","spec","spec/data","spec/data/domain-map",
            "spec/data/domain-map/demo.knowledge.jsonl","spec/data/generated","spec/data/generated/anatomia",
            "spec/data/generated/anatomia/scenes",std::string(generated)+"manifest.json"};
        for (const auto& source_file:extra_sources) {
            const auto& path=source_file.first;
            if (path!="ui/panel.ts" && path!="ui/actions.ts") return false;
            allowed.insert(path);
        }
        for (const auto& file:base_snapshot.files) allowed.insert(generated+file.path);
        for (const auto& file:std::filesystem::recursive_directory_iterator(".")) {
            if (!allowed.erase(file.path().lexically_relative(".").string())) return false;
            const auto status=file.symlink_status();
            if (!std::filesystem::is_directory(status) &&
                (!std::filesystem::is_regular_file(status) || file.hard_link_count()!=1)) return false;
        }
        return allowed.empty();
    } catch (const std::filesystem::filesystem_error&) { return false; }
    std::optional<SceneAuthority> observe() override {
        if (SnapshotFixture::read("ui/page.ts")!=source) return {};
        for (const auto& [path,bytes]:extra_sources)
            if (SnapshotFixture::read(path)!=bytes) return {};
        auto log=SnapshotFixture::read("spec/data/domain-map/demo.knowledge.jsonl");
        pollfd state{watcher,POLLIN,0};
        if (!log || poll(&state,1,0)!=0) return {};
        pin.log=std::move(*log);
        return pin;
    }
    std::optional<std::string> artifact(std::string_view path) override {
        return SnapshotFixture::read(generated+std::string(path));
    }
};

// Private synthetic tree, rooted at the demo project. A new session is
// required after any observed inventory or canonical input change.
struct PlanFixture final : PlanSource {
    static constexpr auto data="spec/data/";
    int events=inotify_init1(IN_NONBLOCK|IN_CLOEXEC);
    std::optional<DomainFiles> pinned;
    ~PlanFixture() override {if (events>=0) close(events);}
    bool stable() const {
        pollfd state{events,POLLIN,0};
        return events>=0 && poll(&state,1,0)==0;
    }
    bool start() try {
        constexpr auto mask=IN_ATTRIB|IN_CREATE|IN_DELETE|IN_DELETE_SELF|IN_MODIFY|IN_MOVE|
            IN_MOVE_SELF|IN_DONT_FOLLOW|IN_ONLYDIR;
        for (auto path:{".","spec","spec/data","spec/data/ontology","spec/data/domain-map",
                       "spec/data/generated","spec/data/generated/anatomia","spec/data/generated/anatomia/scenes"})
            if (inotify_add_watch(events,path,mask)<0) return false;
        pinned=legacy();
        return pinned.has_value();
    } catch (...) {return false;}
    std::optional<DomainFiles> legacy() override try {
        if (!stable()) return {};
        for (auto path:{".anatomia","spec/data/demo.taxonomy.json","spec/data/demo.screens.json",
                       "spec/data/demo.scenes.json","spec/data/scene-annotations"}) {
            struct stat st{};
            if (lstat(path,&st)==0 || errno!=ENOENT) return {};
        }
        DomainFiles files;
        for (const auto& entry:std::filesystem::directory_iterator("spec/data/ontology")) {
            const auto name=entry.path().filename().string();
            if (files.size()>=16 || !name.ends_with(".json") ||
                !std::filesystem::is_regular_file(entry.symlink_status()) || entry.hard_link_count()!=1) return {};
            auto content=SnapshotFixture::read(entry.path().string());
            if (!content || !files.emplace(name,*content).second) return {};
        }
        if (!stable() || files.empty() || (pinned && *pinned!=files)) return {};
        return files;
    } catch (const std::filesystem::filesystem_error&) {return {};}
    std::optional<SceneAuthority> observe() override {
        auto log=SnapshotFixture::read(std::string(data)+"domain-map/demo.knowledge.jsonl");
        if (!log || !stable()) return {};
        return SceneAuthority{"demo",*log,full_ref.generation.head,full_ref.generation.source_revision,{}};
    }
    std::optional<std::string> artifact(std::string_view path) override {
        return SnapshotFixture::read(std::string(data)+"generated/anatomia/"+std::string(path));
    }
};

}

int main(int argc, char** argv) {
    if (argc>=2 && std::string_view(argv[1])=="--code-snapshot") {
        if (argc<6 || argc>9 || std::string_view(argv[4])!="--") return 2;
        CodeFixture snapshot;
        if (!snapshot.start(argv[2],argv[3])) return 2;
        std::vector<std::string_view> args(argv+5,argv+argc);
        return scenes_cli(snapshot,args,std::cout);
    }
    if (argc>=2 && std::string_view(argv[1])=="--plan") {
        PlanFixture plan;
        if (!plan.start()) return 2;
        if (argc>2) {
            if (argc>8 || std::string_view(argv[2])!="--") return 2;
            std::vector<std::string_view> args(argv+3,argv+argc);
            return knowledge_cli(plan,args,std::cout);
        }
        serve_scene_mcp(plan,std::cin,std::cout);
        return 0;
    }
    if (argc >= 4 && std::string_view(argv[1]) == "--snapshot" &&
        (argv[2] == full_ref.generation.head || argv[2] == clear_ref.generation.head) && argv[3] == full_ref.generation.source_revision) {
        SnapshotFixture snapshot;
        if (!snapshot.start()) return 2;
        snapshot.pinned_head=argv[2];
        if (argc>4) {
            if (argc>10 || std::string_view(argv[4])!="--") return 2;
            std::vector<std::string_view> args(argv+5,argv+argc);
            if (!args.empty() && args.front()=="scenes") return scenes_cli(snapshot,args,std::cout);
            return knowledge_cli(snapshot,args,std::cout);
        }
        serve_scene_mcp(snapshot,std::cin,std::cout);
        return 0;
    }
    Fixture store;
    if (argc != 3 || std::string_view(argv[1]) != "--fixture" || !store.select(argv[2])) return 2;
    serve_scene_mcp(store,std::cin,std::cout);
}
