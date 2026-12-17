#include "isolated.hpp"
#include "registry.hpp"
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <linux/openat2.h>
#include <memory>
#include <poll.h>
#include <openssl/evp.h>
#include <cstring>
#include <set>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <sys/wait.h>

namespace anatomia::mcp {
namespace {
using std::string;
using std::string_view;
struct Invalid {};
void require(bool ok) { if (!ok) throw Invalid{}; }
struct Fd {
    int fd;
    explicit Fd(int value):fd(value) {require(fd>=0);}
    void reset(){if (fd>=0) close(fd); fd=-1;}
    ~Fd(){reset();}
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
struct Project {
    std::vector<dag::ScopedSource> scope;
    std::vector<cache::Membership> definitions;
    string root,leaf="repo",ontology="spec/domains";
    using Key=std::pair<string,string>; // project ID and verified fingerprint
    Key key;
    std::map<Key,cache::ProjectAnalysis> analyses;
};

struct Session {
    string cwd_name,model,embedding;
    std::map<string,Project,std::less<>> projects;
    Fd events{inotify_init1(IN_NONBLOCK|IN_CLOEXEC)};
    std::map<string,std::pair<Stamp,string>> pinned;
    std::map<string,string> records;
    std::optional<Registry> registry;
    bool dirty=false,worktree=false;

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
    // Only the trusted local "git init" fixture. No checkout, filters,
    // revisions, user config, shell, optional locks or replacement objects.
    void check_git(const Fd& dir,const char* operation,const char* arg,const char* last,
                   string_view expected) const {
        int ends[2];
        require(pipe2(ends,O_CLOEXEC)==0);
        Fd reader(ends[0]);
        {
            Fd writer(ends[1]);
            const auto pid=fork();
            require(pid>=0);
            if (!pid) {
                if (fchdir(dir.fd) || dup2(writer.fd,1)<0 || dup2(writer.fd,2)<0) _exit(126);
                close(0);
                const char* env[]={"GIT_CONFIG_NOSYSTEM=1","GIT_CONFIG_GLOBAL=/dev/null",
                    "GIT_OPTIONAL_LOCKS=0","GIT_NO_REPLACE_OBJECTS=1","GIT_ALLOW_PROTOCOL=",
                    "GIT_NO_LAZY_FETCH=1","LC_ALL=C",nullptr};
                execle("/usr/bin/git","git","--git-dir=.git","--work-tree=.",
                       "-c","core.fsmonitor=false",operation,arg,last,nullptr,env);
                _exit(127);
            }
            writer.reset();
            bool match=true;
            char buffer[4096];
            for (;;) {
                const auto n=::read(reader.fd,buffer,sizeof buffer);
                if (n<0 && errno==EINTR) continue;
                if (!n) break;
                if (n<0 || !expected.starts_with(string_view(buffer,n))) {
                    match=false;
                    reader.reset();
                    break;
                }
                expected.remove_prefix(n);
            }
            int status=0;
            pid_t done;
            do {done=waitpid(pid,&status,0);} while (done<0 && errno==EINTR);
            require(done==pid && WIFEXITED(status) && WEXITSTATUS(status)==0 &&
                    match && expected.empty());
        }
    }
    void check_stage(const Fd& dir,const Fd& git,const Pins& pins,const string& leaf) {
        const auto admin=leaf+"/.git/";
        require(read(git,"config",admin+"config")==
                "[core]\n\trepositoryformatversion = 0\n\tfilemode = true\n"
                "\tbare = false\n\tlogallrefupdates = true\n");
        const auto head=read(git,"HEAD",admin+"HEAD");
        require(head.starts_with("ref: refs/heads/") && head.ends_with('\n') &&
                cache::safe_relative(head.substr(5,head.size()-6)));
        for (const char* name:{"commondir","config.worktree","shallow"}) {
            struct stat info{};
            require(fstatat(git.fd,name,&info,AT_SYMLINK_NOFOLLOW)<0 && errno==ENOENT);
        }
        const auto objects=child(git.fd,"objects");
        watch(objects);
        require(entries(child(objects.fd,"info")).empty() &&
                entries(child(objects.fd,"pack")).empty());
        string stage;
        for (const auto& [path,oid]:pins.blobs) {
            stage+="H 100644 "+oid+" 0\t"+path;
            stage.push_back('\0');
            const auto prefix=oid.substr(0,2),suffix=oid.substr(2);
            const auto name=admin+"objects/"+prefix+"/"+suffix;
            if (pinned.contains(name)) continue;
            const auto fanout=child(objects.fd,prefix);
            watch(fanout);
            (void)read(fanout,suffix,name);
        }
        check_git(dir,"ls-files","--stage","-vz",stage);
    }
    void load(const Pins& pins,Project& project,const Fd& dir,const string& prefix,unsigned depth) {
        const auto& leaf=project.leaf;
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
                if (worktree) continue; // watch metadata changes, never read the index
                struct stat lock{};
                require(fstatat(git.fd,"index.lock",&lock,AT_SYMLINK_NOFOLLOW)<0 && errno==ENOENT);
                const auto index=read(git,"index",leaf+"/.git/index");
                require(index.size()>=32 && index.starts_with("DIRC") &&
                        pinned.at(leaf+"/.git/index").second==pins.index_sha256);
                unsigned char checksum[EVP_MAX_MD_SIZE];
                std::size_t n=0;
                const auto end=index.size()-20;
                require(EVP_Q_digest(nullptr,"SHA1",nullptr,index.data(),end,checksum,&n)==1 &&
                        n==20 && std::memcmp(checksum,index.data()+end,n)==0);
                check_stage(dir,git,pins,leaf);
                continue;
            }
            const auto path=prefix+name;
            if (!pins.blobs.contains(path)) {
                load(pins,project,child(dir.fd,name),path+"/",depth+1);
                continue;
            }
            auto bytes=read(dir,name,leaf+"/"+path);
            if (worktree) require(pinned.at(leaf+"/"+path).second==pins.blobs.at(path));
            else {
                const auto& oid=pins.blobs.at(path);
                require(dag::staged_blob(bytes,oid));
                const auto root=child(AT_FDCWD,leaf);
                check_git(root,"cat-file","blob",oid.c_str(),bytes);
            }
            if (path.ends_with(".cpp")) project.scope.push_back({path,std::move(bytes)});
            else {
                auto def=cache::parse_membership(bytes);
                require(bool(def));
                // Validate every approved JSON, but only use the selected directory.
                if (path.starts_with(project.ontology+"/")) project.definitions.push_back(std::move(*def));
            }
        }
    }
    explicit Session(const std::vector<Pins>& inputs):cwd_name(std::filesystem::current_path().string()) {
        require(!inputs.empty() && inputs.size()<=8);
        const auto& first=inputs.front();
        model=first.model;
        embedding=first.embedding;
        worktree=first.worktree;
        if (worktree) require(inputs.size()==1 && first.registry_sha256.size()==64 &&
                              !first.project.empty() && first.fingerprint.size()==32 &&
                              first.index_sha256.empty() && embedding.empty());
        require(!model.empty() && (worktree || !embedding.empty()));
        Fd cwd(open(".",O_PATH|O_DIRECTORY|O_CLOEXEC));
        watch(cwd);
        string bytes;
        if (!first.registry_sha256.empty()) {
            bytes=read(cwd,"projects.json","projects.json");
            require(dag::sha256_hex(bytes)==first.registry_sha256);
        } else {
            struct stat info{};
            require(inputs.size()==1 && first.project.empty() &&
                    fstatat(cwd.fd,"projects.json",&info,AT_SYMLINK_NOFOLLOW)<0 && errno==ENOENT);
        }
        // All roots share one watch queue and one final validation barrier.
        for (const auto& pins:inputs) {
            require(pins.registry_sha256==first.registry_sha256 && pins.model==model &&
                    pins.embedding==embedding && pins.worktree==worktree && (worktree || pins.index_sha256.size()==64) &&
                    pins.fingerprint.empty()==first.fingerprint.empty() &&
                    (pins.fingerprint.empty() || !pins.project.empty()) &&
                    !pins.blobs.empty() && pins.blobs.size()<=128 &&
                    (inputs.size()==1 || !pins.project.empty()));
            Project project;
            string id="demo";
            std::optional<Registry> entry;
            if (!bytes.empty()) {
                entry=parse_registry(bytes,cwd_name,pins.project);
                require(bool(entry));
                id=entry->bound;
                project.leaf=entry->leaf;
                project.ontology=entry->ontology;
                if (!registry) {
                    registry=entry;
                    for (const auto& leaf:registry->roots) watch(child(cwd.fd,leaf));
                }
            }
            require(!projects.contains(id));
            project.key.first=id;
            project.root=cwd_name+"/"+project.leaf;
            load_project(cwd,pins,project,entry);
            projects.emplace(id,std::move(project));
        }
        if (worktree) {
            require(current());
            return;
        }
        auto cache_dir=child(cwd.fd,"cache");
        for (const auto& name:entries(cache_dir)) {
            require(name.size()==69 && name.ends_with(".json") &&
                    name.find_first_not_of("0123456789abcdef")==64);
            records.emplace(name.substr(0,64),read(cache_dir,name,"cache/"+name));
        }
        require(!records.empty() && current());
    }

    void load_project(const Fd& cwd,const Pins& pins,Project& project,
                      const std::optional<Registry>& config) {
        for (const auto& [path,id]:pins.blobs) {
            require(id.find_first_not_of("0123456789abcdef")==string::npos &&
                    cache::safe_relative(path) && id.size()==(worktree?64u:40u) &&
                    !path.contains("/.git/") && !path.contains("/dist/") &&
                    !path.contains("/node_modules/") && !path.contains("/.anatomia/") &&
                    ((path.starts_with("src/") && path.ends_with(".cpp")) ||
                     ((path.substr(0,path.rfind('/'))=="spec/domains" ||
                       path.substr(0,path.rfind('/'))==project.ontology) &&
                      path.ends_with(".json") && !path.ends_with("/builtins.json"))));
        }
        load(pins,project,child(cwd.fd,project.leaf),"",0);
        require(!project.scope.empty() && !project.definitions.empty());
        if (!pins.fingerprint.empty()) {
            // src/project/fingerprint.ts, restricted to our complete .cpp/JSON
            // inventory. One pass over unique sorted ASCII paths also deduplicates
            // overlapping config roots. Never trust a size/mtime memo here.
            require(bool(config));
            string stamps;
            for (const auto& item:pins.blobs) {
                const auto& path=item.first;
                if (!path.ends_with(".cpp") && !config->stamp_spec &&
                    !(config->explicit_ontology && path.starts_with(project.ontology+"/"))) continue;
                const auto file=pinned.find(project.leaf+"/"+path);
                require(file!=pinned.end());
                stamps+=project.root+"/"+path;
                stamps.push_back('\0');
                stamps+=file->second.second;
                stamps.push_back('\n');
            }
            const auto hash=dag::sha256_hex(stamps);
            require(hash && hash->substr(0,32)==pins.fingerprint);
            project.key={config->bound,hash->substr(0,32)};
        }
    }

    bool current() const {
        if (registry && cwd_name!=std::filesystem::current_path().string()) return false;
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
    std::optional<string> request(string_view id,std::optional<string_view> patch) {
        auto it=projects.find(id);
        if (it==projects.end() || (worktree && patch)) return {};
        auto& project=it->second;
        auto hit=project.analyses.find(project.key);
        const auto* analysis=hit==project.analyses.end() ? nullptr : &hit->second;
        if (dirty) return {};
        dirty=true;
        try {
            if (!current()) return {};
            std::optional<cache::ProjectAnalysis> pending;
            if (!analysis) pending=cache::ProjectAnalysis::build(project.scope,project.definitions,project.root,model);
            const auto* context=analysis ? analysis : (pending ? &*pending : nullptr);
            std::optional<string> response;
            if (context && patch) {
                response=context->verify(*patch,embedding,[&](string_view key)->cache::CardBytes {
                    auto it=records.find(string(key));
                    if (it==records.end()) return std::unexpected(cache::CardError::miss);
                    return it->second;
                });
            } else if (context) {
                response="{\"project\":\""+it->first+"\",\"files\":"+std::to_string(context->files())+
                    R"(,"functions":)"+std::to_string(context->functions())+
                    R"(,"cacheHit":)"+(analysis?"true":"false")+"}";
            }
            if (!current()) return {};
            if (response && pending) project.analyses.emplace(project.key,std::move(*pending));
            dirty=false;
            return response;
        } catch (Invalid) {return {};}
          catch (const std::filesystem::filesystem_error&) {return {};}
    }
};
}

knowledge::ProjectBinding isolated_session(const std::vector<Pins>& inputs) {
    try {
        auto session=std::make_shared<Session>(inputs);
        knowledge::ProjectBinding projects;
        if (session->registry) {
            projects.selected=session->registry->selected;
            projects.list=[session]{return session->list();};
        }
        projects.request=[session](string_view id,std::optional<string_view> patch){
            return session->request(id,patch);
        };
        return projects;
    } catch (Invalid) {return {};}
      catch (const std::filesystem::filesystem_error&) {return {};}
}
}
