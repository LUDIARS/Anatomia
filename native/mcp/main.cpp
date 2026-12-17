#include "isolated.hpp"
#include "../knowledge/scene_mcp.hpp"
#include <iostream>

int main(int argc,char** argv) {
    if (argc<7 || argc>135 || std::string_view(argv[1])!="--isolated-git") return 2;
    anatomia::mcp::Pins pins{argv[2],argv[3],argv[4],{}, {}, {}};
    for (int i=5;i<argc;++i) {
        std::string arg=argv[i];
        if (i==5 && arg.starts_with("--registry=")) {
            pins.registry_sha256=arg.substr(11);
            if (pins.registry_sha256.size()!=64) return 2;
            continue;
        }
        if (i==6 && !pins.registry_sha256.empty() && arg.starts_with("--project=")) {
            pins.project=arg.substr(10);
            if (pins.project.empty()) return 2;
            continue;
        }
        if (arg.size()<42 || arg[40]!=':' ||
            !pins.blobs.emplace(arg.substr(41),arg.substr(0,40)).second) return 2;
    }
    auto session=anatomia::mcp::isolated_session(std::move(pins));
    if (!session.verify || !session.analyze) {
        std::cerr<<"Isolated Git snapshot unavailable\n";
        return 2;
    }
    anatomia::knowledge::serve_verify_mcp(session.verify,std::cin,std::cout,session.analyze,session.projects);
}
