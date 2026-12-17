#include "../duplication.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>

using namespace anatomia::cache;
namespace {
int checks = 0;
void check(bool ok) {
    if (!ok) { std::cerr << "card check " << checks+1 << " failed\n"; std::exit(1); }
    ++checks;
}
}

int main(int argc, char** argv) {
    if (argc!=2) return 2;
    std::ifstream in(argv[1]);
    std::string key, multi, card;
    std::getline(in,key);
    std::getline(in,multi);
    std::getline(in,card);
    const std::string a = "078c69fc303574ed", b = "0123456789abcdef";
    CardQuery q{"state-machine",{a},"stub"};
    check(card_key(q)==key);
    check(card_key({q.domain,{a,b,a},q.model})==multi);
    check(card_key({q.domain,{b,a,a},q.model})==multi);
    check(card_key({q.domain,{a,b},q.model})!=multi);
    int calls = 0;
    auto bytes = card;
    auto store = [&](std::string_view k)->CardBytes {
        ++calls;
        if (k!=key) return std::unexpected(CardError::miss);
        return bytes;
    };
    check(read_card(q,store)==card);
    check(read_card({q.domain,{b},q.model},store)==std::unexpected(CardError::miss));
    check(read_card({q.domain,{a},"other"},store)==std::unexpected(CardError::miss));
    check(read_card({"other",{a},q.model},store)==std::unexpected(CardError::miss));
    check(!read_card({q.domain,{},q.model},store));
    check(!read_card({q.domain,{"not-an-anchor"},q.model},store));
    check(!read_card({q.domain,{a},std::string("m\0v",3)},store));
    check(calls==4);
    for (auto token : {a,key,q.domain,std::string("low")}) {
        bytes = card;
        bytes[bytes.find(token)] = 'x';
        check(read_card(q,store)==std::unexpected(CardError::unsupported_record));
    }
    bytes = card + "{}";
    check(!read_card(q,store));
    bytes = card;
    bytes.insert(1,"\"domain\":\"other\",");
    check(!read_card(q,store));
    for (std::size_t n=0; n<card.size(); ++n) {
        bytes = card.substr(0,n);
        check(!read_card(q,store));
    }
    // Keys captured from verify.golden, not re-derived by the code under test.
    std::string vector=R"({"vector":[-2]})";
    auto hit=[&](std::string_view k)->CardBytes {
        if (k==key) return card;
        if (k=="9a0ad61c79dc34fa558a1265e6a3eed2e8d3615fbff4a4b2fe592239f4cc545a" ||
            k=="9a8512900d05fe713076c2c1dafd535164bd7769b6cd8fca61be420f23526558")
            return vector;
        return std::unexpected(CardError::miss);
    };
    auto score=[&](std::vector<CardQuery> queries, std::string_view model="embed") {
        return duplication("echo int echo(int x)",queries,model,hit);
    };
    auto one=score({q});
    check(one && one->blocked() && one->domain==q.domain);
    check(!score({q},"other"));
    check(!score({q},""));
    check(!score({{q.domain,{a},"other"}}));
    check(!score({q,q}));
    check(!score({}));
    vector=R"({"vector":[1)";
    for (int i=1;i<4096;++i) vector+=",0";
    vector+="]}";
    auto max=score({q});
    check(max && max->blocked());
    vector.insert(vector.size()-2,",0");
    check(!score({q}));
    std::cout << checks << " checks including " << card.size() << " truncated prefixes\n";
}
