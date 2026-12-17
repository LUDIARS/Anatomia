#include "isolated.hpp"
#include "../knowledge/scene_mcp.hpp"
#include <iostream>

int main(int argc,char** argv) {
    if (argc<7 || argc>1053) return 2;
    std::vector<anatomia::mcp::Pins> inputs;
    const std::string_view mode=argv[1];
    if (mode=="--isolated-worktree") {
        // One registered project, no staged preimage, patch or embedding provider.
        inputs.push_back({{},argv[3],{},{},argv[2],argv[4],argv[5],true});
        for (int i=6;i<argc;++i) {
            std::string arg=argv[i];
            if (arg.size()<66 || arg[64]!=':' ||
                !inputs.front().blobs.emplace(arg.substr(65),arg.substr(0,64)).second) return 2;
        }
    } else if (mode=="--isolated-git") {
        inputs.push_back({argv[2],argv[3],argv[4],{}, {}, {}, {}});
        for (int i=5;i<argc;++i) {
            auto& pins=inputs.back();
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
            // Further groups each supply their own index digest and full blob list.
            if (arg.starts_with("--project=")) {
                if (pins.project.empty() || pins.blobs.empty() || inputs.size()>=8 ||
                    arg.size()==10 || ++i>=argc) return 2;
                inputs.push_back({argv[i],pins.model,pins.embedding,{},pins.registry_sha256,arg.substr(10),{}});
                continue;
            }
            if (arg.starts_with("--fingerprint=")) {
                if (pins.project.empty() || !pins.blobs.empty() || !pins.fingerprint.empty()) return 2;
                pins.fingerprint=arg.substr(14);
                if (pins.fingerprint.size()!=32 ||
                    pins.fingerprint.find_first_not_of("0123456789abcdef")!=std::string::npos) return 2;
                continue;
            }
            if (arg.size()<42 || arg[40]!=':' ||
                !pins.blobs.emplace(arg.substr(41),arg.substr(0,40)).second) return 2;
        }
    } else return 2;
    auto session=anatomia::mcp::isolated_session(inputs);
    if (!session.request) {
        std::cerr<<"Isolated Git snapshot unavailable\n";
        return 2;
    }
    anatomia::knowledge::serve_verify_mcp({},std::cin,std::cout,session);
}
