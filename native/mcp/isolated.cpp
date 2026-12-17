#include "isolated.hpp"
#include "catalog.hpp"
#include "find.hpp"
#include <algorithm>
#include <sys/resource.h>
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
Stamp stamp(const Fd& file,off_t limit=65536) {
    struct stat st{};
    require(fstat(file.fd,&st)==0 && S_ISREG(st.st_mode) && st.st_nlink==1 &&
            st.st_size>0 && st.st_size<=limit && st.st_uid==geteuid() &&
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
    string read(const Fd& parent,const string& name,const string& path,off_t limit=65536) {
        const auto object=child(parent.fd,name);
        const auto prior=stamp(object,limit);

        Fd data(open(object.proc().c_str(),O_RDONLY|O_CLOEXEC|O_NONBLOCK));
        string bytes(static_cast<std::size_t>(prior.size),'\0');
        require(::read(data.fd,bytes.data(),bytes.size())==prior.size && stamp(data,limit)==prior);
        auto digest=dag::sha256_hex(bytes);
        require(digest && pinned.emplace(path,std::pair{prior,*digest}).second);
        return bytes;
    }
    // Only the trusted local "git init" fixture. No checkout, filters,
    // revisions, user config, shell, optional locks or replacement objects.
    bool check_git(const Fd& dir,const char* operation,const char* arg,const char* last,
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
                constexpr rlimit memory{512*1024*1024,512*1024*1024},cpu{5,5};
                if (setrlimit(RLIMIT_AS,&memory) || setrlimit(RLIMIT_CPU,&cpu)) _exit(126);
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
            require(done==pid && WIFEXITED(status) && match && expected.empty());
            if (string_view(operation)=="check-ignore" && WEXITSTATUS(status)==1) return false;
            require(WEXITSTATUS(status)==0);
            return true;
        }
    }
    // Preserve the local SHA-1 fixture boundary. The Git trailer protects
    // format consistency, while read() pins the entire file with SHA-256.
    static string_view checked_trailer(string_view bytes) {
        require(bytes.size()>=20);
        const auto end=bytes.size()-20;
        unsigned char checksum[EVP_MAX_MD_SIZE];
        std::size_t n=0;
        require(EVP_Q_digest(nullptr,"SHA1",nullptr,bytes.data(),end,checksum,&n)==1 &&
                n==20 && std::memcmp(checksum,bytes.data()+end,n)==0);
        return bytes.substr(end);
    }
    // Hash compressed storage in fixed chunks. Never allocate the pack or
    // request decompression of unrelated historical objects from Git.
    static string pack_digest(const Fd& data,const Stamp& prior,string* header=nullptr,
                              string* trailer=nullptr) {
        using Context=std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)>;
        Context full(EVP_MD_CTX_new(),EVP_MD_CTX_free);
        Context git(EVP_MD_CTX_new(),EVP_MD_CTX_free);
        require(prior.size>=32 && full && git &&
                EVP_DigestInit_ex(full.get(),EVP_sha256(),nullptr)==1 &&
                EVP_DigestInit_ex(git.get(),EVP_sha1(),nullptr)==1);
        char buffer[65536];
        off_t left=prior.size-20;
        while (left) {
            const auto size=std::min<off_t>(left,sizeof buffer);
            require(::read(data.fd,buffer,size)==size &&
                    EVP_DigestUpdate(full.get(),buffer,size)==1);
            if (header && header->empty()) header->assign(buffer,12);
            if (trailer) require(EVP_DigestUpdate(git.get(),buffer,size)==1);
            left-=size;
        }
        require(::read(data.fd,buffer,20)==20 && EVP_DigestUpdate(full.get(),buffer,20)==1 &&
                stamp(data,prior.size)==prior);
        unsigned char digest[EVP_MAX_MD_SIZE];
        unsigned n=0;
        if (trailer) {
            require(EVP_DigestFinal_ex(git.get(),digest,&n)==1 && n==20 &&
                    std::memcmp(digest,buffer,20)==0);
            trailer->assign(buffer,20);
        }
        require(EVP_DigestFinal_ex(full.get(),digest,&n)==1 && n==32);
        return string(reinterpret_cast<char*>(digest),n);
    }
    off_t pack_budget=128*1024*1024;
    static constexpr off_t side_limit=4*1024*1024;
    void check_one_pack(const Fd& pack,const string& admin,const string& base,bool reverse) {
        const auto prefix=admin+"objects/pack/"+base;
        const auto object=child(pack.fd,base+".pack");
        const auto prior=stamp(object,pack_budget);
        pack_budget-=prior.size;
        Fd data(open(object.proc().c_str(),O_RDONLY|O_CLOEXEC|O_NONBLOCK));
        string header,checksum;
        auto digest=pack_digest(data,prior,&header,&checksum);
        require(header.compare(0,8,"PACK\0\0\0\2",8)==0 &&
                pinned.emplace(prefix+".pack",std::pair{prior,std::move(digest)}).second);
        string hex;
        constexpr char digits[]="0123456789abcdef";
        for (unsigned char b:checksum) {
            hex+=digits[b>>4];
            hex+=digits[b&15];
        }
        require(base=="pack-"+hex);
        const auto index=read(pack,base+".idx",prefix+".idx",side_limit);
        checked_trailer(index);
        require(index.size()>=1072 && index.compare(0,8,"\xfftOc\0\0\0\2",8)==0 &&
                string_view(index).substr(index.size()-40,20)==checksum);
        // Small v2 indexes only. A reverse index must map each entry back
        // to an increasing offset in this exact pack, even with a valid hash.
        const auto word=[](const string& data,std::size_t pos) {
            std::size_t result=0;
            for (unsigned i=0;i<4;++i)
                result=(result<<8)|static_cast<unsigned char>(data.at(pos+i));
            return result;
        };
        const auto count=word(index,1028);
        require(count>0 && count<=(index.size()-1072)/28 &&
                index.size()==1072+28*count && word(header,8)==count);
        // Validate the v2 lookup tables before Git consults them. Unused
        // historical objects need not be expanded to check these bounds.
        std::size_t seen=0;
        std::vector<std::size_t> offsets;
        offsets.reserve(count);
        for (unsigned bucket=0;bucket<256;++bucket) {
            const auto end=word(index,8+4*bucket);
            require(end>=seen && end<=count);
            for (;seen<end;++seen) {
                const auto pos=1032+20*seen;
                require(static_cast<unsigned char>(index[pos])==bucket &&
                        (!seen || std::memcmp(index.data()+pos-20,index.data()+pos,20)<0));
                offsets.push_back(word(index,1032+24*count+4*seen));
            }
        }
        std::sort(offsets.begin(),offsets.end());
        require(offsets.front()==12 && offsets.back()<static_cast<std::size_t>(prior.size-20) &&
                std::adjacent_find(offsets.begin(),offsets.end())==offsets.end());
        if (reverse) {
            const auto rev=read(pack,base+".rev",prefix+".rev",side_limit);
            checked_trailer(rev);
            require(rev.size()==52+4*count && rev.compare(0,12,"RIDX\0\0\0\1\0\0\0\1",12)==0 &&
                    string_view(rev).substr(rev.size()-40,20)==checksum);
            for (std::size_t i=0;i<count;++i) {
                const auto slot=word(rev,12+4*i);
                require(slot<count);
                require(word(index,1032+24*count+4*slot)==offsets[i]);
            }
        }
    }
    // Only the ordinary v1 SHA-1 writer layout. Check the small, fixed
    // directory and the entire path list before Git can resolve any names.
    // Git itself verifies object offsets against the loaded pack indexes.
    void check_midx(const Fd& dir,const Fd& pack,const string& admin,
                    const std::set<string>& bases) {
        const auto data=read(pack,"multi-pack-index",admin+"objects/pack/multi-pack-index",side_limit);
        checked_trailer(data);
        require(data.size()>=72+1024+20 && data.compare(0,8,"MIDX\1\1\4\0",8)==0);
        const auto word=[&](std::size_t pos) {
            std::size_t value=0;
            for (unsigned i=0;i<4;++i)
                value=value*256+static_cast<unsigned char>(data.at(pos+i));
            return value;
        };
        require(word(8)==bases.size());
        string names;
        for (const auto& base:bases) {
            names+=base+".idx";
            names.push_back('\0');
        }
        while (names.size()%4) names.push_back('\0');
        const auto fanout=72+names.size();
        require(fanout+1024<=data.size()-20 && data.compare(72,names.size(),names)==0);
        const auto count=word(fanout+1020);
        require(count && count<=(data.size()-20-fanout-1024)/28 &&
                fanout+1024+28*count==data.size()-20);
        const auto chunk=[&](std::size_t pos,const char* tag,std::size_t offset) {
            require(data.compare(pos,4,tag,4)==0 && word(pos+4)==0 && word(pos+8)==offset);
        };
        chunk(12,"PNAM",72);
        chunk(24,"OIDF",fanout);
        chunk(36,"OIDL",fanout+1024);
        chunk(48,"OOFF",fanout+1024+20*count);
        chunk(60,"\0\0\0\0",data.size()-20);
        check_git(dir,"multi-pack-index","verify","--no-progress",{});
    }
    bool check_pack(const Fd& dir,const Fd& objects,const string& admin) {
        const auto info=child(objects.fd,"info");
        const auto pack=child(objects.fd,"pack");
        const auto metadata=entries(info),files=entries(pack);
        if (files.empty()) {
            require(metadata.empty());
            return false;
        }
        std::set<string> bases,allowed;
        for (const auto& name:files) {
            if (!name.ends_with(".pack")) continue;
            const auto base=name.substr(0,name.size()-5);
            require(base.size()==45 && base.starts_with("pack-") &&
                    base.find_first_not_of("0123456789abcdef",5)==string::npos &&
                    bases.size()<16 && bases.insert(base).second);
            allowed.insert(name);
            allowed.insert(base+".idx");
            if (files.contains(base+".rev")) allowed.insert(base+".rev");
        }
        const bool midx=files.contains("multi-pack-index");
        if (midx) allowed.insert("multi-pack-index");
        require(files==allowed && !bases.empty());
        if (!metadata.empty()) {
            require(metadata==std::set<string>{"packs"});
            const auto listing=read(info,"packs",admin+"objects/info/packs");
            string_view rest=listing;
            auto names=bases;
            while (!names.empty()) {
                require(rest.size()>=53 && rest.starts_with("P ") &&
                        rest.substr(47,6)==".pack\n" && names.erase(string(rest.substr(2,45)))==1);
                rest.remove_prefix(53);
            }
            require(rest=="\n");
        }
        for (const auto& base:bases)
            check_one_pack(pack,admin,base,files.contains(base+".rev"));
        if (midx) check_midx(dir,pack,admin,bases);
        return true;
    }
    static bool missing(const Fd& dir,const string& name) {
        struct stat st{};
        if (fstatat(dir.fd,name.c_str(),&st,AT_SYMLINK_NOFOLLOW)==0) return false;
        require(errno==ENOENT);
        return true;
    }
    void local_config(const Fd& git,const string& admin) {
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
    }
    // Validate the complete inventory before loading any approved source.
    // Only ignore classification can consult the index, never analysis bytes.
    void inventory(const Pins& pins,const string& leaf,const Fd& root) {
        const auto git=child(root.fd,".git");
        watch(git);
        const auto admin=leaf+"/.git/";
        local_config(git,admin);
        const auto info=child(git.fd,"info");
        watch(info);
        bool rules=false;
        if (!missing(info,"exclude")) {
            const auto text=read(info,"exclude",admin+"info/exclude");
            for (std::size_t i=0;i<text.size();++i)
                if ((!i || text[i-1]=='\n') && text[i]!='#' && text[i]!='\n') rules=true;
        }
        unsigned budget=256;
        std::size_t found=0;
        auto scan=[&](auto&& self,const Fd& dir,const string& prefix,unsigned depth)->void {
            require(depth<=16);
            watch(dir);
            if (depth && !missing(dir,".git")) {
                // Check only the marker. Never resolve its target.
                const auto marker=child(dir.fd,".git");
                struct stat st{};
                require(fstat(marker.fd,&st)==0);
                if (S_ISDIR(st.st_mode)) return;
                const auto text=read(dir,".git",leaf+"/"+prefix+".git");
                require(text.starts_with("gitdir: ") && text.contains("/worktrees/") &&
                        text.ends_with('\n') && text.find('\n')==text.size()-1);
                return;
            }
            auto names=entries(dir);
            if (!depth) require(names.erase(".git")==1);
            if (names.erase(".gitignore")) {
                (void)read(dir,".gitignore",leaf+"/"+prefix+".gitignore");
                rules=true;
            }
            for (const auto& name:names) {
                const auto path=prefix+name;
                require(budget>0 && cache::safe_relative(path) && !path.starts_with('-'));
                --budget;
                const auto item=child(dir.fd,name);
                struct stat st{};
                require(fstat(item.fd,&st)==0);
                if (S_ISDIR(st.st_mode)) {
                    if (name!="node_modules" && name!="dist" && name!=".anatomia")
                        self(self,item,path+"/",depth+1);
                    continue;
                }
                require(S_ISREG(st.st_mode));
                if (rules) {
                    if (!pinned.contains(admin+"index")) {
                        require(missing(git,"index.lock"));
                        const auto index=read(git,"index",admin+"index");
                        require(index.size()>=32 && index.starts_with("DIRC"));
                        checked_trailer(index);
                    }
                    if (check_git(root,"check-ignore","-q",path.c_str(),{})) continue;
                }
                require(pins.blobs.contains(path));
                ++found;
            }
        };
        scan(scan,root,"",0);
        require(found==pins.blobs.size());
    }
    void check_stage(const Fd& dir,const Fd& git,const Pins& pins,const string& leaf) {
        const auto admin=leaf+"/.git/";
        local_config(git,admin);
        const auto objects=child(git.fd,"objects");
        watch(objects);
        const bool packed=check_pack(dir,objects,admin);
        string stage;
        for (const auto& [path,oid]:pins.blobs) {
            stage+="H 100644 "+oid+" 0\t"+path;
            stage.push_back('\0');
            const auto prefix=oid.substr(0,2),suffix=oid.substr(2);
            const auto name=admin+"objects/"+prefix+"/"+suffix;
            if (pinned.contains(name)) continue;
            // Only actual absence permits a packed lookup. Existing entries
            // must pass the loose-file checks even if Git has another copy.
            if (packed && missing(objects,prefix)) continue;
            const auto fanout=child(objects.fd,prefix);
            watch(fanout);
            if (packed && missing(fanout,suffix)) continue;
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
        if (!worktree) require(entries(dir)==expected);
        else if (prefix.empty()) inventory(pins,leaf,dir);
        for (const auto& name:expected) {
            if (name==".git") {
                require(prefix.empty());
                const auto git=child(dir.fd,name);
                watch(git);
                if (worktree) continue; // inventory already checked the ignore inputs
                struct stat lock{};
                require(fstatat(git.fd,"index.lock",&lock,AT_SYMLINK_NOFOLLOW)<0 && errno==ENOENT);
                const auto index=read(git,"index",leaf+"/.git/index");
                require(index.size()>=32 && index.starts_with("DIRC") &&
                        pinned.at(leaf+"/.git/index").second==pins.index_sha256);
                checked_trailer(index);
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
                check_git(root,"cat-file","-s",oid.c_str(),std::to_string(bytes.size())+"\n");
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
    // ProjectManager.cache.dirFor(id)/domain-locator, in an isolated home.
    // No repository walk, card lookup, recovery or generation publication.
    string catalog,generation_id;
    detail::Catalog metadata;
    std::map<string,string> shards;
    Session(string_view registry_digest,string_view project):cwd_name(std::filesystem::current_path().string()) {
        require(!project.empty() && registry_digest.size()==64);
        Fd home(open(".",O_PATH|O_DIRECTORY|O_CLOEXEC));
        watch(home);
        const auto bytes=read(home,"projects.json","projects.json");
        require(pinned.at("projects.json").second==registry_digest);
        registry=parse_registry(bytes,cwd_name,project);
        require(registry && registry->bound==project);
        watch(child(home.fd,registry->leaf));
        const auto cache=child(home.fd,"cache");
        watch(cache);
        const auto owner=child(cache.fd,registry->bound);
        watch(owner);
        const auto locator=child(owner.fd,"domain-locator");
        watch(locator);
        const auto base="cache/"+registry->bound+"/domain-locator/";
        const auto id=detail::active_generation(read(locator,"current.json",base+"current.json",128));
        require(id.has_value());
        const auto generation=child(locator.fd,*id);
        watch(generation);
        catalog=read(generation,"catalog.json",base+*id+"/catalog.json");
        generation_id=*id;
        require(detail::catalog_v1(catalog,project,metadata) && current());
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
            if (stamp(object,prior.size)!=prior) return false;
            Fd data(open(object.proc().c_str(),O_RDONLY|O_CLOEXEC|O_NONBLOCK));
            if (path.ends_with(".pack")) {
                if (pack_digest(data,prior)!=digest) return false;
                continue;
            }
            string bytes(static_cast<std::size_t>(prior.size),'\0');
            if (::read(data.fd,bytes.data(),bytes.size())!=prior.size ||
                stamp(data,prior.size)!=prior || dag::sha256_hex(bytes)!=digest) return false;
        }
        pollfd state{events.fd,POLLIN,0};
        return poll(&state,1,0)==0;
    }
    const string& shard(const string& key) {
        auto it=shards.find(key);
        if (it==shards.end()) {
            const auto cache=child(AT_FDCWD,"cache");
            const auto owner=child(cache.fd,registry->bound);
            const auto locator=child(owner.fd,"domain-locator");
            const auto dir=child(locator.fd,generation_id);
            auto path="cache/"+registry->bound+"/domain-locator/"+generation_id+"/"+key;
            it=shards.emplace(key,read(dir,key,path)).first;
        }
        return it->second;
    }
    std::optional<string> lookup(string_view anchor) {
        if (dirty || !registry || anchor.size()!=16 ||
            anchor.find_first_not_of("0123456789abcdef")!=string_view::npos) return {};
        dirty=true;
        try {
            if (!current()) return {};
            detail::AnchorLookup matches;
            std::size_t remaining=1024*1024;
            for (const auto& domain:metadata.domains) {
                const auto& bytes=shard(domain.shard);
                if (bytes.size()>remaining || !matches.scan(domain,bytes,anchor)) return {};
                remaining-=bytes.size();
            }
            auto result=matches.render(metadata,anchor);
            if (!result || !current()) return {};
            dirty=false;
            return result;
        } catch (Invalid) {return {};}
          catch (const std::filesystem::filesystem_error&) {return {};}
    }
    std::optional<string> functions(knowledge::FunctionQuery q) {
        if (dirty || !registry) return {};
        const detail::Domain* selected=nullptr;
        for (const auto& d:metadata.domains) {
            if (d.id!=q.domain || (!q.layer.empty() && d.layer!=q.layer)) continue;
            if (selected) return {};
            selected=&d;
        }
        if (!selected) return {};
        dirty=true;
        try {
            if (!current()) return {};
            auto result=detail::function_page(metadata,*selected,shard(selected->shard),q);
            if (!result || !current()) return {};
            dirty=false;
            return result;
        } catch (Invalid) {return {};}
          catch (const std::filesystem::filesystem_error&) {return {};}
    }
    std::optional<string> pinned_response(const string& response) {
        if (dirty || !registry) return {};
        dirty=true;
        try {
            if (!current()) return {};
            auto result=response;
            if (!current()) return {};
            dirty=false;
            return result;
        } catch (Invalid) {return {};}
          catch (const std::filesystem::filesystem_error&) {return {};}
    }
    // All operations run against one fenced generation. Publish a new
    // analysis only after successful completion and the final identity check.
    std::optional<string> request(string_view id,std::optional<string_view> patch,
                                  std::optional<knowledge::FindQuery> query={}) {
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
            if (query && !worktree) {
                response=find_symbols(project.scope,project.definitions,project.root,*query);
            } else if (context && patch) {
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

// Only called with JSON produced by parse_registry: no empty containers,
// escaped quotes, or backslashes can occur in its validated output.
static string pretty_registry(string_view compact) {
    string out;
    unsigned indent=0;
    bool quoted=false;
    auto line=[&]{ out+='\n'; out.append(indent,' '); };
    for (const char c:compact) {
        if (c=='"') quoted=!quoted;
        if (quoted) {out+=c;continue;}
        if (c=='}' || c==']') {indent-=2;line();}
        out+=c;
        if (c=='{' || c=='[') {indent+=2;line();}
        if (c==',') line();
        if (c==':') out+=' ';
    }
    return out;
}

std::optional<string> project_cli(const Pins& pins,std::span<char*> args) {
    if (pins.worktree || pins.project.empty() || pins.registry_sha256.empty() || args.empty()) return {};
    const string_view action=args.front();
    if (action!="list" && action!="spec") return {};
    bool json=false,explicit_id=false;
    for (const string_view arg:args.subspan(1)) {
        if (arg=="--json" || arg=="-j") {
            if (json) return {};
            json=true;
        } else {
            if (action!="spec" || explicit_id || arg!=pins.project) return {};
            explicit_id=true;
        }
    }
    try {
        Session session({pins});
        if (!session.registry || !session.current()) return {};
        const auto& reg=*session.registry;
        string out;
        if (action=="list") {
            out=json ? pretty_registry(reg.response) : reg.list_text;
        } else {
            // The pinned ontology is always under <root>/spec. Requiring
            // explicit saved dirs avoids Node's discovery/persistence branch.
            if (!reg.has_spec || (!explicit_id && reg.selected!=reg.bound)) return {};
            const auto dir=session.projects.at(reg.bound).root+"/spec";
            const string source=reg.auto_spec ? "auto" : "configured";
            if (json) {
                out=pretty_registry("{\"project\":\""+reg.bound+"\",\"source\":\""+source+
                                    "\",\"dirs\":[\""+dir+"\"]}");
            } else {
                out="spec source for \""+reg.bound+"\": "+source+"\n  "+dir;
                if (reg.auto_spec) out+="\n  spec: auto-detected -> "+dir;
                out+="\n  (set: anatomia project spec <id> --set <dir> [--set <dir>...] / clear: --clear)";
            }
        }
        if (!session.current()) return {};
        return out;
    } catch (Invalid) {return {};}
      catch (const std::filesystem::filesystem_error&) {return {};}
}

knowledge::ProjectBinding catalog_session(string_view digest,string_view id) {
    try {
        auto session=std::make_shared<Session>(digest,id);
        knowledge::ProjectBinding projects;
        projects.selected=session->registry->selected;
        projects.domains=[session](string_view requested)->std::optional<string> {
            if (requested!=session->registry->bound) return {};
            return session->pinned_response(session->catalog);
        };
        projects.lookup=[session](string_view requested,string_view anchor)->std::optional<string> {
            if (requested!=session->registry->bound) return {};
            return session->lookup(anchor);
        };
        projects.functions=[session](string_view requested,knowledge::FunctionQuery q)->std::optional<string> {
            if (requested!=session->registry->bound) return {};
            return session->functions(q);
        };
        return projects;
    } catch (Invalid) {return {};}
      catch (const std::filesystem::filesystem_error&) {return {};}
}

knowledge::ProjectBinding isolated_session(const std::vector<Pins>& inputs) {
    try {
        auto session=std::make_shared<Session>(inputs);
        knowledge::ProjectBinding projects;
        if (session->registry) {
            projects.selected=session->registry->selected;
            if (!session->worktree) projects.find=[session](string_view id,knowledge::FindQuery query) {
                return session->request(id,std::nullopt,query);
            };
            projects.list=[session]{return session->pinned_response(session->registry->response);};
        }
        projects.request=[session](string_view id,std::optional<string_view> patch){
            return session->request(id,patch);
        };
        return projects;
    } catch (Invalid) {return {};}
      catch (const std::filesystem::filesystem_error&) {return {};}
}
}
