// Read-only subset of src/cache/{transcript,stats,cost-estimate}.ts.
#include "record.hpp"
#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <map>
#include <poll.h>
#include <set>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace {
using std::string;
using std::string_view;
using std::to_string;
using anatomia::cache::detail::Record;
struct Invalid {};
void require(bool ok) { if (!ok) throw Invalid{}; }

struct File {
    int fd;
    explicit File(int value):fd(value) { require(fd>=0); }
    File(const File&)=delete;
    ~File() { close(fd); }
};

string read_all(int fd) {
    struct stat st{};
    require(!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_nlink==1 &&
            st.st_uid==geteuid() && st.st_size>=0 && st.st_size<=1048576);
    string bytes(st.st_size,'\0');
    require(pread(fd,bytes.data(),bytes.size(),0)==st.st_size);
    return bytes;
}

string text(Record& r) {
    string s;
    require(r.text(s) && s.size()<=128);
    return s;
}

unsigned long long number(Record& r) {
    r.space();
    auto start=r.rest.data();
    unsigned long long n{};
    const auto [end,ec]=std::from_chars(start,start+r.rest.size(),n);
    require(ec==std::errc{} && (end-start==1 || *start!='0') && n<=9007199254740991ULL);
    r.rest.remove_prefix(end-start);
    return n;
}

void label(const string& s) {
    // JS object index keys and inherited properties have different ordering/semantics.
    static const std::set<string> reserved={"constructor","prototype","__proto__","toString",
        "valueOf","hasOwnProperty","isPrototypeOf","propertyIsEnumerable","toLocaleString",
        "__defineGetter__","__defineSetter__","__lookupGetter__","__lookupSetter__"};
    require(!s.empty() && s.find_first_not_of("0123456789")!=s.npos &&
            s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.:-")==s.npos &&
            !reserved.contains(s));
}

struct Tally {
    unsigned gets=0,hits=0;
    unsigned misses() const { return gets-hits; }
    double rate() const { return gets ? double(hits)/gets : 0; }
    void add(bool hit) { ++gets; hits+=hit; }
};
struct Groups {
    std::map<string,Tally> values;
    std::vector<string> order;
    void add(const string& key,bool hit) {
        if (!values.contains(key)) {
            require(order.size()<128);
            order.push_back(key);
        }
        values[key].add(hit);
    }
};
constexpr std::array<string_view,4> fields={"inputTokens","outputTokens","cacheReadTokens","cacheCreationTokens"};
using Usage=std::array<unsigned long long,4>;

Usage usage(Record& r) {
    Usage result{};
    std::set<string> keys;
    require(r.take('{'));
    do {
        const auto key=text(r);
        const auto it=std::ranges::find(fields,key);
        require(it!=fields.end() && keys.insert(key).second && r.take(':'));
        auto n=number(r);
        require(n<=100000000);
        result[it-fields.begin()]=n;
    } while (r.take(','));
    require(keys.size()==fields.size() && r.take('}'));
    return result;
}

struct Report {
    Tally global;
    Groups spaces,sessions;
    Usage tokens{};
    unsigned calls=0,saved=0;
    void event(Record r) {
        string kind,session,ns;
        Usage counts{};
        bool hit=false;
        std::set<string> keys;
        require(r.take('{'));
        do {
            const auto key=text(r);
            require(keys.insert(key).second && r.take(':'));
            if (key=="kind") kind=text(r);
            else if (key=="session") session=text(r);
            else if (key=="ns") ns=text(r);
            else if (key=="ts") (void)number(r);
            else if (key=="usage") counts=usage(r);
            else if (key=="model") require(!text(r).empty());
            else if (key=="key") {
                auto hash=text(r);
                require((hash.size()==32 || hash.size()==64) &&
                        hash.find_first_not_of("0123456789abcdef")==string::npos);
            } else if (key=="hit") {
                r.space();
                hit=r.rest.starts_with("true");
                require(hit || r.rest.starts_with("false"));
                r.rest.remove_prefix(hit?4:5);
            } else throw Invalid{};
        } while (r.take(','));
        require(r.take('}') && r.end() && keys.contains("ts"));
        label(session);
        if (kind=="get") {
            require(keys.contains("key") && keys.contains("hit") && !keys.contains("usage"));
            label(ns);
            global.add(hit);
            spaces.add(ns,hit);
            sessions.add(session,hit);
            if (hit && (ns=="card" || ns=="phase" || ns=="embedding")) ++saved;
        } else {
            require(kind=="llm" && keys.size()==5 && keys.contains("model") && keys.contains("usage"));
            ++calls;
            for (unsigned i=0;i<4;++i) tokens[i]+=counts[i];
        }
    }
    unsigned long long saved_tokens() const {
        return calls ? std::round(saved*(double(tokens[0]+tokens[1])/calls)) : 0;
    }
    double price() const {
        const auto in=calls?double(tokens[0])/calls:1500;
        const auto out=calls?double(tokens[1])/calls:400;
        return (in/1000000)*5+(out/1000000)*25;
    }
};

string decimal(double v,int digits=-1) {
    // Positive binary half-ties round up in JS toFixed, even in to_chars.
    double whole;
    if (digits>=0 && std::modf(std::ldexp(v,digits),&whole)==0.5)
        v=std::nextafter(v,INFINITY);
    char buffer[64];
    using enum std::chars_format;
    auto [ptr,ec]=digits>=0 ? std::to_chars(buffer,buffer+64,v,fixed,digits) :
        std::to_chars(buffer,buffer+64,v,v>0 && v<1e-6 ? scientific : fixed);
    require(ec==std::errc{});
    string out(buffer,ptr);
    if (auto i=out.find("e-0");i!=string::npos) out.erase(i+2,1);
    return out;
}

string json(const Report& r) {
    auto tally=[](const Tally& t,string pad) {
        return "{\n"+pad+"  \"gets\": "+to_string(t.gets)+",\n"+pad+"  \"hits\": "+to_string(t.hits)+
            ",\n"+pad+"  \"misses\": "+to_string(t.misses())+",\n"+pad+"  \"hitRate\": "+decimal(t.rate())+"\n"+pad+"}";
    };
    auto group=[&](const Groups& g) {
        string s="{";
        for (const auto& name:g.order) {
            if (s.size()>1) s+=',';
            s+="\n    \""+name+"\": "+tally(g.values.at(name),"    ");
        }
        if (!g.order.empty()) s+="\n  ";
        return s+"}";
    };
    string s="{\n  \"global\": "+tally(r.global,"  ")+",\n  \"byNamespace\": "+group(r.spaces)+
        ",\n  \"bySession\": "+group(r.sessions)+",\n  \"llmCalls\": "+to_string(r.calls)+",\n  \"tokens\": {";
    for (unsigned i=0;i<4;++i) {
        if (i) s+=',';
        s+="\n    \""+string(fields[i])+"\": "+to_string(r.tokens[i]);
    }
    s+="\n  },\n  \"estimatedCallsSaved\": "+to_string(r.saved)+
        ",\n  \"estimatedTokensSaved\": "+to_string(r.saved_tokens())+",\n  \"cost\": ";
    if (!r.global.gets) return s+"null\n}";
    const auto p=r.price();
    return s+"{\n    \"perCallUsd\": "+decimal(p)+",\n    \"basis\": \""+(r.calls?"measured":"assumed")+
        "\",\n    \"savedUsd\": "+decimal(p*r.global.hits)+",\n    \"spentUsd\": "+decimal(p*r.global.misses())+
        ",\n    \"projectedUsd\": "+decimal(p*r.global.gets)+"\n  }\n}";
}

string human(const Report& r) {
    auto line=[](string name,const Tally& t) {
        auto h=to_string(t.hits),g=to_string(t.gets);
        name.resize(std::max<std::size_t>(24,name.size()),' ');
        return "  "+name+" "+string(6-h.size(),' ')+h+"/"+g+string(6-g.size(),' ')+
               " hit  ("+decimal(t.rate()*100,1)+"%)";
    };
    string s="Anatomia cache — hit rate (structural + LLM)\n\n"+line("GLOBAL",r.global);
    if (!r.global.gets) return s+"\n\n  (no cache events recorded — set ANATOMIA_CACHE_LOG and run analyze/verify)";
    auto append=[&](const Groups& g) {
        auto names=g.order;
        // Array.sort() on [key, object] compares the comma after the key too.
        std::ranges::sort(names,{},[](const string& key){return key+",";});
        for (const auto& name:names) s+="\n"+line(name,g.values.at(name));
    };
    s+="\n\nby namespace:";
    append(r.spaces);
    s+="\n\nby session:";
    append(r.sessions);
    auto cost=[&](unsigned n){return string(r.calls?"$":"~$")+decimal(n*r.price(),4);};
    return s+"\n\nLLM calls made:        "+to_string(r.calls)+
        "\n  calls saved (hits):  "+to_string(r.saved)+
        "\n  tokens in/out:       "+to_string(r.tokens[0])+" / "+to_string(r.tokens[1])+
        " (prompt-cache read "+to_string(r.tokens[2])+", create "+to_string(r.tokens[3])+")"+
        "\n  est. tokens saved:   ~"+to_string(r.saved_tokens())+" (hits × mean call size)"+
        "\n\nestimated cost (claude-opus-4-8, "+(r.calls?"measured":"assumed")+"):"+
        "\n  saved by cache:     "+cost(r.global.hits)+"  (hits avoided)"+
        "\n  spent (misses):     "+cost(r.global.misses())+"\n  without cache:      "+cost(r.global.gets);
}

int run(int argc,char** argv) {
    require(argc>=2 && string_view(argv[1])=="cache-stats");
    bool as_json=false;
    const char* path=nullptr;
    for (int i=2;i<argc;++i) {
        const string_view arg=argv[i];
        if (arg=="-j" || arg=="--json") { require(!as_json); as_json=true; }
        else {
            require((arg=="-l" || arg=="--log") && !path && ++i<argc);
            path=argv[i];
        }
    }
    if (!path) path=std::getenv("ANATOMIA_CACHE_LOG");
    if (!path || !*path) {
        std::cout<<"no transcript: set ANATOMIA_CACHE_LOG (and run verify/analyze via MCP) or pass --log <path.jsonl>\n";
        return 1;
    }
    for (auto name:{"MODEL","INPUT_PER_MTOK","OUTPUT_PER_MTOK","CALL_INPUT_TOKENS","CALL_OUTPUT_TOKENS"})
        require(!std::getenv(("ANATOMIA_COST_"+string(name)).c_str()));
    const string_view leaf=path;
    require(leaf.size()<=128 && leaf.ends_with(".jsonl") && leaf.front()!='.' &&
        leaf.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==leaf.npos);
    File events(inotify_init1(IN_NONBLOCK|IN_CLOEXEC));
    require(inotify_add_watch(events.fd,".",IN_MODIFY|IN_ATTRIB|IN_CREATE|IN_DELETE|
        IN_DELETE_SELF|IN_MOVE_SELF|IN_MOVED_FROM|IN_MOVED_TO)>=0);
    File file(open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK));
    const auto bytes=read_all(file.fd);
    string_view input=bytes;
    Report report;
    unsigned lines=0;
    while (!input.empty()) {
        const auto end=input.find('\n');
        require(end<=4096 && ++lines<=4096);
        const auto line=input.substr(0,end);
        if (line.find_first_not_of(" \t\r")!=line.npos) report.event({line});
        input.remove_prefix(end+1);
    }
    const auto result=as_json?json(report):human(report);
    pollfd event{events.fd,POLLIN,0};
    require(read_all(file.fd)==bytes && poll(&event,1,0)==0);
    std::cout<<result<<'\n';
    return std::cout.flush()?0:2;
}
}
int main(int argc,char** argv) {
    try { return run(argc,argv); }
    catch (Invalid) { std::cerr<<"Cache transcript unavailable or unsupported\n"; return 2; }
}
