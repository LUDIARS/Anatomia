#include "isolated.hpp"
#include "registry.hpp"
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <linux/openat2.h>
#include <memory>
#include <poll.h>
#include <set>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace anatomia::mcp {
namespace {
using std::string;
using std::string_view;
struct Invalid {};
void require(bool ok) { if (!ok) throw Invalid{}; }
struct Fd {
    int fd;
    explicit Fd(int value):fd(value) {require(fd>=0);}
    ~Fd(){close(fd);}
    Fd(const Fd&)=delete;
    string proc() const {return "/proc/self/fd/"+std::to_string(fd);}
};

Fd child(int parent,const string& name) {
    require(cache::safe_relative(name) && !name.contains('/'));
    open_how how{};
    how.flags=O_PATH|O_CLOEXEC;
    how.resolve=RESOLVE_BENEATH|RESOLVE_NO_SYMLINKS|RESOLVE_NO_XDEV;
    return Fd(static_cast<int>(syscall(SYS_openat2,parent,name.c_str(),&how,sizeof how)));
}

struct Stamp {
    dev_t device;
    ino_t inode;
    off_t size;
    time_t seconds;
    long nanos;
    bool operator==(const Stamp&) const=default;
};
Stamp stamp(const Fd& file) {
    struct stat st{};
    require(fstat(file.fd,&st)==0 && S_ISREG(st.st_mode) && st.st_nlink==1 &&
            st.st_size>0 && st.st_size<=65536 && st.st_uid==geteuid() &&
            !(st.st_mode&(S_IXUSR|S_IXGRP|S_IXOTH)));
    return {st.st_dev,st.st_ino,st.st_size,st.st_ctim.tv_sec,st.st_ctim.tv_nsec};
}

struct Closedir { void operator()(DIR* dir) const { closedir(dir); } };
struct Session {
    Pins pins;
    Fd events{inotify_init1(IN_NONBLOCK|IN_CLOEXEC)};
    std::map<string,std::pair<Stamp,string>> pinned;
    std::map<string,string> records;
    std::vector<dag::ScopedSource> scope;
    std::vector<cache::Membership> definitions;
    string root,leaf="repo",ontology="spec/domains";
    std::optional<Registry> registry;
    bool dirty=false;
    std::optional<cache::ProjectAnalysis> analysis;

    // Watches are armed before enumeration. No event is consumed: overflow,
    // replacement, unlink, write, or even a change followed by restoration
    // permanently invalidates the snapshot. This is for local Linux files.
    void watch(const Fd& dir) const {
        constexpr auto mask=IN_ONLYDIR|IN_MODIFY|IN_ATTRIB|IN_CREATE|IN_DELETE|
            IN_DELETE_SELF|IN_MOVE_SELF|IN_MOVED_FROM|IN_MOVED_TO;
        require(inotify_add_watch(events.fd,dir.proc().c_str(),mask)>=0);
    }
    std::set<string> entries(const Fd& dir) const {
        watch(dir);
        std::unique_ptr<DIR,Closedir> stream(opendir(dir.proc().c_str()));
        require(bool(stream));
        std::set<string> names;
        for (;;) {
            errno=0;
            auto* entry=readdir(stream.get());
            if (!entry) {require(errno==0);return names;}
            string name=entry->d_name;
            if (name=="." || name=="..") continue;
            require(names.size()<128 && names.insert(name).second);
        }
    }
    string read(const Fd& parent,const string& name,const string& path) {
        const auto object=child(parent.fd,name);
        const auto prior=stamp(object);

        Fd data(open(object.proc().c_str(),O_RDONLY|O_CLOEXEC|O_NONBLOCK));
        string bytes(static_cast<std::size_t>(prior.size),'\0');
        require(::read(data.fd,bytes.data(),bytes.size())==prior.size && stamp(data)==prior);
        auto digest=dag::sha256_hex(bytes);
        require(digest && pinned.emplace(path,std::pair{prior,*digest}).second);
        return bytes;
    }
    void load(const Fd& dir,const string& prefix,unsigned depth) {
        require(depth<=16);
        std::set<string> expected;
        for (const auto& [path,id]:pins.blobs)
            if (path.starts_with(prefix)) {
                const auto rest=path.substr(prefix.size());
                expected.insert(rest.substr(0,rest.find('/')));
            }
        if (prefix.empty()) expected.insert(".git");
        require(entries(dir)==expected);
        for (const auto& name:expected) {
            if (name==".git") {
                require(prefix.empty());
                const auto git=child(dir.fd,name);
                watch(git);
                struct stat lock{};
                require(fstatat(git.fd,"index.lock",&lock,AT_SYMLINK_NOFOLLOW)<0 && errno==ENOENT);
                auto digest=dag::sha256_hex(read(git,"index",leaf+"/.git/index"));
                require(digest && *digest==pins.index_sha256);
                continue;
            }
            const auto path=prefix+name;
            if (!pins.blobs.contains(path)) {
                load(child(dir.fd,name),path+"/",depth+1);
                continue;
            }
            auto bytes=read(dir,name,leaf+"/"+path);
            require(dag::staged_blob(bytes,pins.blobs.at(path)));
            if (path.ends_with(".cpp")) scope.push_back({path,std::move(bytes)});
            else {
                auto def=cache::parse_membership(bytes);
                require(bool(def));
                // Validate every staged JSON, but only use the selected directory.
                if (path.starts_with(ontology+"/")) definitions.push_back(std::move(*def));
            }
        }
    }
    explicit Session(Pins input):pins(std::move(input)) {
        require(pins.index_sha256.size()==64 && !pins.model.empty() && !pins.embedding.empty() &&
                pins.blobs.size()<=128);
        initialize(cwd_path());
    }

    static string cwd_path() {return std::filesystem::current_path().string();}
    void initialize(const string& cwd_name) {
        Fd cwd(open(".",O_PATH|O_DIRECTORY|O_CLOEXEC));
        watch(cwd);
        if (!pins.registry_sha256.empty()) {
            auto bytes=read(cwd,"projects.json","projects.json");
            require(dag::sha256_hex(bytes)==pins.registry_sha256);
            registry=parse_registry(bytes,cwd_name,pins.project);
            require(bool(registry));
            for (const auto& entry:registry->roots) watch(child(cwd.fd,entry));
            leaf=registry->leaf;
            ontology=registry->ontology;
        } else {
            struct stat info{};
            require(pins.project.empty() && fstatat(cwd.fd,"projects.json",&info,AT_SYMLINK_NOFOLLOW)<0 && errno==ENOENT);
        }
        root=cwd_name+"/"+leaf;
        for (const auto& [path,id]:pins.blobs) {
            require(cache::safe_relative(path) && id.size()==40 &&
                    !path.contains("/.git/") && !path.contains("/dist/") &&
                    !path.contains("/node_modules/") && !path.contains("/.anatomia/") &&
                    ((path.starts_with("src/") && path.ends_with(".cpp")) ||
                     ((path.substr(0,path.rfind('/'))=="spec/domains" ||
                       path.substr(0,path.rfind('/'))==ontology) &&
                      path.ends_with(".json") && !path.ends_with("/builtins.json"))));
        }
        load(child(cwd.fd,leaf),"",0);
        require(!scope.empty() && !definitions.empty());
        auto cache_dir=child(cwd.fd,"cache");
        for (const auto& name:entries(cache_dir)) {
            require(name.size()==69 && name.ends_with(".json") &&
                    name.find_first_not_of("0123456789abcdef")==64);
            records.emplace(name.substr(0,64),read(cache_dir,name,"cache/"+name));
        }
        require(!records.empty() && current());
    }

    bool current() const {
        if (registry && root!=cwd_path()+"/"+leaf) return false;
        // Re-resolve from the pinned working directory without following links.
        // fstat also catches changes that directory notifications alone miss.
        for (const auto& [path,identity]:pinned) {
            const auto& [prior,digest]=identity;
            open_how how{};
            how.flags=O_PATH|O_CLOEXEC;
            how.resolve=RESOLVE_BENEATH|RESOLVE_NO_SYMLINKS|RESOLVE_NO_XDEV;
            Fd object(static_cast<int>(syscall(SYS_openat2,AT_FDCWD,path.c_str(),&how,sizeof how)));
            if (stamp(object)!=prior) return false;
            Fd data(open(object.proc().c_str(),O_RDONLY|O_CLOEXEC|O_NONBLOCK));
            string bytes(static_cast<std::size_t>(prior.size),'\0');
            if (::read(data.fd,bytes.data(),bytes.size())!=prior.size ||
                stamp(data)!=prior || dag::sha256_hex(bytes)!=digest) return false;
        }
        pollfd state{events.fd,POLLIN,0};
        return poll(&state,1,0)==0;
    }
    std::optional<string> list() {
        if (dirty || !registry) return {};
        dirty=true;
        try {
            if (!current()) return {};
            auto result=registry->response;
            if (!current()) return {};
            dirty=false;
            return result;
        } catch (Invalid) {return {};}
          catch (const std::filesystem::filesystem_error&) {return {};}
    }
    // Both operations run against one fenced generation. Publish a new
    // analysis only after successful completion and the final identity check.
    std::optional<string> request(std::optional<string_view> patch) {
        if (dirty) return {};
        dirty=true;
        try {
            if (!current()) return {};
            std::optional<cache::ProjectAnalysis> pending;
            if (!analysis) pending=cache::ProjectAnalysis::build(scope,definitions,root,pins.model);
            const auto& context=analysis ? analysis : pending;
            std::optional<string> response;
            if (context && patch) {
                response=context->verify(*patch,pins.embedding,[&](string_view key)->cache::CardBytes {
                    auto it=records.find(string(key));
                    if (it==records.end()) return std::unexpected(cache::CardError::miss);
                    return it->second;
                });
            } else if (context) {
                response="{\"project\":\""+(registry?registry->bound:string("demo"))+"\",\"files\":"+std::to_string(context->files())+
                    R"(,"functions":)"+std::to_string(context->functions())+
                    R"(,"cacheHit":)"+(analysis?"true":"false")+"}";
            }
            if (!current()) return {};
            if (response && pending) analysis=std::move(pending);
            dirty=false;
            return response;
        } catch (Invalid) {return {};}
          catch (const std::filesystem::filesystem_error&) {return {};}
    }
};
}

Operations isolated_session(Pins pins) {
    try {
        auto session=std::make_shared<Session>(std::move(pins));
        knowledge::ProjectBinding projects;
        if (session->registry) {
            projects={session->registry->bound,session->registry->selected,[session]{return session->list();}};
        }
        return {[session](string_view diff){return session->request(diff);},
                [session](){return session->request(std::nullopt);},std::move(projects)};
    } catch (Invalid) {return {};}
      catch (const std::filesystem::filesystem_error&) {return {};}
}
}
