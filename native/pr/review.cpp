// Isolated, trusted, static synthetic repositories only. No report publisher.
#include "../dag/source.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace review {
namespace fs=std::filesystem;
using std::string;
using std::string_view;
using namespace anatomia::dag;
void require(bool ok) { if (!ok) throw std::runtime_error("unsupported or incomplete input"); }

struct Request { string root,base; bool enforced; };
Request parse(int argc,char** argv) {
    require((argc==7 || argc==8) && string_view(argv[1])=="pr-review" &&
            string_view(argv[2])=="--repo" && string_view(argv[4])=="--base" &&
            string_view(argv[6])=="--json" &&
            (argc==7 || string_view(argv[7])=="--enforce-dual-layer-domain-gate"));
    Request req{argv[3],argv[5],argc==8};
    const auto& ref=req.base;
    require(!req.root.empty() && !ref.empty() && ref.size()<=128 &&
            ref.front()!='-' && !ref.contains("..") &&
            ref.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-")==string::npos);
    return req;
}

// Fixed local plumbing only. No shell, checkout, hooks, filter, textconv or fetch.
string git(const string& root,std::initializer_list<string> args) {
    std::vector<const char*> cmd{"/usr/bin/git","--no-optional-locks","--no-replace-objects",
        "--git-dir=.git","--work-tree=.","-c","core.hooksPath=/dev/null","-c","core.fsmonitor=false"};
    for (const auto& a:args) cmd.push_back(a.c_str());
    cmd.push_back(nullptr);
    const char* env[]={"PATH=/nonexistent","GIT_CONFIG_NOSYSTEM=1","GIT_CONFIG_GLOBAL=/dev/null",
        "GIT_ALLOW_PROTOCOL=","GIT_NO_LAZY_FETCH=1","GIT_TERMINAL_PROMPT=0","LC_ALL=C",nullptr};
    int fd[2];
    require(pipe(fd)==0);
    const auto pid=fork();
    if (!pid) {
        close(fd[0]);
        if (chdir(root.c_str()) || dup2(fd[1],1)<0 || dup2(fd[1],2)<0) _exit(126);
        close(fd[1]);
        execve(cmd[0],const_cast<char* const*>(cmd.data()),const_cast<char* const*>(env));
        _exit(127);
    }
    close(fd[1]);
    string out;
    char buf[4096];
    ssize_t n=0;
    while (pid>0 && out.size()<=65536 && (n=read(fd[0],buf,sizeof buf))>0)
        out.append(buf,n);
    close(fd[0]);
    int status{};
    require(pid>0 && waitpid(pid,&status,0)==pid && WIFEXITED(status) &&
            WEXITSTATUS(status)==0 && n==0 && out.size()<=65536);
    return out;
}

string oid(string s) {
    require(s.size()==41 && s.back()=='\n');
    s.pop_back();
    require(s.find_first_not_of("0123456789abcdef")==string::npos);
    return s;
}

using Tree=std::map<string,string>;
Tree tree(const string& root,const string& commit) {
    std::istringstream rows(git(root,{"ls-tree","-z",commit}));
    Tree result;
    for (string row;std::getline(rows,row,'\0');) {
        require(row.starts_with("100644 blob ") && row.size()>53 && row[52]=='\t');
        const auto path=row.substr(53);
        require(path.size()<=96 && path.ends_with(".cpp") && path.front()!='.' &&
                path.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.-")==string::npos);
        require(result.emplace(path,oid(row.substr(12,40)+"\n")).second && result.size()<=16);
    }
    require(!result.empty());
    return result;
}

struct Fn { string path; SourceAnchor fn; std::vector<string> calls; };
using Index=std::map<string,Fn>;
Index index_tree(const string& root,const Tree& files,bool current) {
    Index result;
    std::set<string> names,ids;
    string index;
    for (const auto& [path,id]:files) {
        auto bytes=git(root,{"cat-file","blob",id});
        require(!bytes.empty() && bytes.ends_with('\n') && std::ranges::count(bytes,'\n')<=32);
        if (current) {
            const auto file=fs::path(root)/path;
            require(fs::is_regular_file(fs::symlink_status(file)) && fs::hard_link_count(file)==1 &&
                    fs::file_size(file)==bytes.size() && (fs::status(file).permissions() & fs::perms::owner_exec)==fs::perms::none);
            std::ifstream in(file);
            string read(bytes.size(),'\0');
            require(in.read(read.data(),read.size()).good() && read==bytes && in.peek()==EOF && !in.bad());
            index+="100644 "+id+" 0\t"+path+'\0';
        }
        auto unit=graph_unit(bytes,path);
        require(unit.has_value());
        for (size_t i=0;i<unit->located.functions.size();++i) {
            const auto& f=unit->located.functions[i];
            require(names.insert(f.normalized.name).second && ids.insert(f.anchors.id).second);
            const auto key=path+" "+f.normalized.name+" "+f.signature_text;
            require(result.emplace(key,Fn{path,f,unit->calls.at(i)}).second);
        }
    }
    if (current) require(git(root,{"ls-files","--stage","-z"})==index);
    return result;
}

struct Metric { string key, structural; unsigned value; };
struct Evidence {
    string merge,head;
    std::vector<Fn> added,changed,removed;
    std::vector<Metric> rows;
    double average{};
    unsigned maximum{},score{};
};

void metrics(Evidence& out,const Index& after) {
    unsigned total=0;
    for (const auto& [key,item]:after) {
        std::set<string> targets;
        for (const auto& call:item.calls) {
            const auto target=std::ranges::find_if(after,[&](const auto& pair){
                return pair.second.fn.normalized.name==call;
            });
            require(target!=after.end() && target->second.path==item.path &&
                    target->second.fn.signature_text.starts_with("int "+call+"(int ") &&
                    !target->second.fn.signature_text.contains(',') && target->first!=key);
            targets.insert(call);
        }
        const auto& n=item.fn.normalized;
        require(n.signature.find_first_of("\n\r\t\"\\")==string::npos);
        // extract.ts declarationContext includes the top-level function itself.
        auto digest=sha256_hex("[\""+item.path+"\",\"\",\""+n.name+"\",\""+n.signature+"\",[\"function:"+n.name+"\"]]");
        require(digest.has_value());
        const auto value=1u+static_cast<unsigned>(targets.size());
        out.rows.push_back({*digest,item.fn.anchors.structural_hash,value});
        total+=value;
        out.maximum=std::max(out.maximum,value);
    }
    require(!out.rows.empty());
    std::ranges::sort(out.rows,{},&Metric::key);
    double avg=double(total)/out.rows.size();
    out.average=std::round(avg*1000)/1000;
    out.score=std::lround(100/(1+(avg-1)/4));
}

Evidence collect(const Request& req) {
    const auto& root=req.root;
    const auto admin=fs::path(root)/".git";
    require(fs::is_directory(fs::symlink_status(root)) && fs::is_directory(fs::symlink_status(admin)) &&
            fs::is_regular_file(fs::symlink_status(admin/"config")) && fs::file_size(admin/"config")==0);
    for (auto path:{"shallow","info/grafts","objects/info/alternates","commondir","config.worktree"})
        require(!fs::exists(fs::symlink_status(admin/path)));
    auto resolve=[&](const string& ref){return oid(git(root,{"rev-parse","--verify",ref+"^{commit}"}));};
    const auto base=resolve(req.base);
    Evidence out;
    out.head=resolve("HEAD");
    out.merge=oid(git(root,{"merge-base","--all",base,out.head}));
    const auto old=tree(root,out.merge), now=tree(root,out.head);
    require(old.size()==now.size() && old!=now);
    for (const auto& [path,id]:old) require(now.contains(path));
    for (const auto& entry:fs::directory_iterator(root))
        require(entry.path().filename()==".git" || now.contains(entry.path().filename().string()));
    const auto before=index_tree(root,old,false),after=index_tree(root,now,true);
    for (const auto& [key,item]:after) {
        auto prior=before.find(key);
        if (prior==before.end()) out.added.push_back(item);
        else if (prior->second.fn.anchors.id!=item.fn.anchors.id) out.changed.push_back(item);
    }
    for (const auto& [key,item]:before) if (!after.contains(key)) out.removed.push_back(item);
    auto by_source=[](const Fn& f){return std::tie(f.path,f.fn.start_line);};
    std::ranges::stable_sort(out.added,{},by_source);
    std::ranges::stable_sort(out.changed,{},by_source);
    std::ranges::stable_sort(out.removed,{},by_source);
    metrics(out,after);
    require(resolve(req.base)==base && resolve("HEAD")==out.head);
    return out;
}

// A policy calculation only. These counts must be independently derived.
struct Gate { bool pass,would_block,blocking; };
Gate gate(bool enforce,unsigned violations) {
    return {!violations,violations!=0,enforce && violations!=0};
}
int verdict(bool enforce,std::optional<unsigned> unclassified,std::optional<unsigned> unowned) {
    if (!unclassified || !unowned) return 2;
    return gate(enforce,*unclassified).blocking || gate(enforce,*unowned).blocking ? 1 : 0;
}
}

#ifndef REVIEW_UNIT
int main(int argc,char** argv) try {
    const auto request=review::parse(argc,argv);
    const auto input=review::collect(request);
    // No complete domain/spec/architecture report can be produced yet.
    std::cerr<<"pr-review unavailable: domain, spec and architecture evidence incomplete\n";
    return 2;
} catch (...) {
    std::cerr<<"pr-review unavailable: unsupported command or unverified input\n";
    return 2;
}
#endif
