#include "../membership.hpp"
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace anatomia::cache;
void require(bool ok,const std::string& reason) {
    if (!ok) throw std::runtime_error(reason);
}

int main(int argc,char** argv) {
    if (argc!=2) return 2;
    std::ifstream in(argv[1]);
    std::vector<Membership> domains, single;
    std::set<std::string> names;
    std::string line;
    for (int i=0;i<10;++i) {
        std::getline(in,line);
        auto d=parse_membership(line);
        require(d && names.insert(d->domain).second,"definition "+std::to_string(i));
        if (d->domain=="supply-verify") require(d->filters.size()==17,"incomplete definition");
        for (const auto& f:d->filters) single.push_back({d->domain,{f}});
        domains.push_back(std::move(*d));
    }
    require(names.contains("supply-verify") && single.size()==92,"definition set");
    std::string path,bits;
    unsigned rows=0;
    std::set<std::size_t> covered;
    while (in>>path>>bits) {
        const auto absolute="/synthetic/"+path;
        require(bits.size()==single.size(),"short row");
        std::size_t offset=0;
        for (auto& d:domains) {
            const auto expected=bits.substr(offset,d.filters.size()).contains('1');
            require(d.owns(path,absolute,"echo")==expected,d.domain+" "+path);
            offset+=d.filters.size();
        }
        for (std::size_t i=0;i<single.size();++i) {
            require(single[i].owns(path,absolute,"echo")==(bits[i]=='1'),path+" "+std::to_string(i));
            if (bits[i]=='1') covered.insert(i);
        }
        ++rows;
    }
    require(in.eof() && rows==472 && covered.size()==92,"incomplete path coverage");
    const std::string prefix=R"({"name":"bad","description":"bad","presetRules":[],"templateRules":[],"membership":[{"pathPattern":"^ok[.]cpp$"},{"pathPattern":")";
    for (auto bad:{"^x.ts$","^x\\\\.ts","^x/.*$","^x/[^/]*$","^x/[^/]+.mjs$",
                   "(^|/)x/(a|).mjs$","(^|/)x/(a|b|c).mjs$","(^|/)x/(a|b)*.mjs$",
                   "(^|/)x/(a|b).mjs","(^|/)x/(a|b)..mjs$","(^|/)x/.+.mjs$",
                   "(^|/)x/(?:a|b).mjs$","(^|/)../x.mjs$","^/x/[^/]+$","^x/[^/]+\\\\.js$"}) {
        require(!parse_membership(prefix+bad+"\"}]}"),bad);
    }
    std::cout<<"10 complete definitions, 92 filters, "<<rows<<" paths, 15 malformed or unsupported rejected\n";
}
