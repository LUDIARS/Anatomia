#include "isolated.hpp"
#include "../knowledge/scene_mcp.hpp"
#include <iostream>
#include <charconv>

namespace {
using namespace std::literals;
using std::string_view;
using anatomia::knowledge::FindQuery;
using anatomia::knowledge::SymbolOutput;

// Parse only the command tail. A CLI argument never supplies snapshot authority.
std::optional<FindQuery> parse_symbols(int argc,char** argv,string_view bound) {
    if (argc<4 || bound.empty()) return {};
    const string_view command=argv[0];
    const auto op=command=="find" ? "anatomia.find"sv :
                  command=="callers" ? "anatomia.callers"sv :
                  command=="callees" ? "anatomia.callees"sv : ""sv;
    if (op.empty()) return {};
    FindQuery query{{},"exact",20,op,SymbolOutput::text};
    bool project=false,mode=false,limit=false;
    for (int i=1;i<argc;++i) {
        const string_view arg=argv[i];
        if (arg=="--project" || arg=="-p") {
            if (project || ++i>=argc || argv[i]!=bound) return {};
            project=true;
        } else if (arg=="--json" || arg=="-j") {
            if (query.output==SymbolOutput::pretty) return {};
            query.output=SymbolOutput::pretty;
        } else if (arg=="--mode") {
            if (mode || command!="find" || ++i>=argc) return {};
            mode=true;
            query.mode=argv[i];
        } else if (arg=="--limit") {
            if (limit || ++i>=argc) return {};
            limit=true;
            const string_view value=argv[i];
            const auto end=value.data()+value.size();
            const auto [ptr,ec]=std::from_chars(value.data(),end,query.limit);
            if (ec!=std::errc{} || ptr!=end || !query.limit) return {};
        } else {
            if (arg.empty() || arg.starts_with('-') || !query.name.empty()) return {};
            query.name=arg;
        }
    }
    if (!project || query.name.empty()) return {};
    return query;
}
}


int main(int argc,char** argv) {
    if (argc==4 && string_view(argv[1])=="--isolated-map") {
        const string_view registry=argv[2],project=argv[3];
        if (!registry.starts_with("--registry=") || !project.starts_with("--project=")) return 2;
        auto session=anatomia::mcp::catalog_session(registry.substr(11),project.substr(10));
        if (!session.domains) {
            std::cerr<<"Prepared catalog unavailable\n";
            return 2;
        }
        anatomia::knowledge::serve_catalog_mcp(std::cin,std::cout,session);
        return 0;
    }
    if (argc<7 || argc>1053) return 2;
    std::vector<anatomia::mcp::Pins> inputs;
    const std::string_view mode=argv[1];
    std::optional<FindQuery> symbols;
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
            if (arg=="--") {
                if (inputs.size()!=1 || pins.registry_sha256.empty() || pins.blobs.empty()) return 2;
                if (i+1<argc && std::string_view(argv[i+1])=="project") {
                    const auto result=anatomia::mcp::project_cli(pins,{argv+i+2,argv+argc});
                    if (!result) {
                        std::cerr<<"Project metadata unavailable\n";
                        return 2;
                    }
                    std::cout<<*result<<'\n';
                    return std::cout.flush() ? 0 : 2;
                }
                symbols=parse_symbols(argc-i-1,argv+i+1,pins.project);
                if (!symbols) return 2;
                break;
            }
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
    if (symbols) {
        if (!session.find) return 2;
        const auto result=session.find(inputs.front().project,*symbols);
        if (!result) {
            std::cerr<<"Symbol lookup unavailable\n";
            return 2;
        }
        std::cout<<*result<<'\n';
        return std::cout.flush() ? 0 : 2;
    }
    anatomia::knowledge::serve_verify_mcp({},std::cin,std::cout,session);
}
