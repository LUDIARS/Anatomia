#include "isolated.hpp"
#include "../knowledge/scene_mcp.hpp"
#include <iostream>

int main(int argc,char** argv) {
    if (argc<7 || argc>133 || std::string_view(argv[1])!="--isolated-git") return 2;
    anatomia::mcp::Pins pins{argv[2],argv[3],argv[4],{}};
    for (int i=5;i<argc;++i) {
        std::string arg=argv[i];
        if (arg.size()<42 || arg[40]!=':' ||
            !pins.blobs.emplace(arg.substr(41),arg.substr(0,40)).second) return 2;
    }
    auto verify=anatomia::mcp::isolated_session(std::move(pins));
    if (!verify) {
        std::cerr<<"Isolated Git snapshot unavailable\n";
        return 2;
    }
    anatomia::knowledge::serve_verify_mcp(verify,std::cin,std::cout,true);
}
