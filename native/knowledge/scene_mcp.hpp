#pragma once
#include "scene_replay.hpp"
#include <iosfwd>
#include <functional>

namespace anatomia::knowledge {
// Isolated MCP stdio subset for the synthetic demo project, optional checked display annotations.
// Same read gates as the corresponding MCP tools, single pinned demo snapshot.
int scenes_cli(SceneSource&,std::span<const std::string_view>,std::ostream&);
int knowledge_cli(SceneSource&,std::span<const std::string_view>,std::ostream&);
void serve_scene_mcp(SceneSource&, std::istream&, std::ostream&);

// Dedicated read-only verify session. The verifier returns validated verdict JSON
// or no value on a cache miss, unsupported input, or invalid evidence.
using CachedVerify = std::function<std::optional<std::string>(std::string_view)>;
using CachedAnalysis = std::function<std::optional<std::string>()>;
enum class SymbolOutput { compact, pretty, text };
struct FindQuery {
    std::string_view name,mode;
    std::size_t limit;
    std::string_view operation;
    SymbolOutput output=SymbolOutput::compact;
};
struct FunctionQuery {
    std::string_view domain,layer,name;
    std::size_t limit=50,offset=0;
};
struct ProjectBinding {
    std::string selected="demo";
    std::function<std::optional<std::string>(std::string_view,std::optional<std::string_view>)> request;
    CachedAnalysis list;
    std::function<std::optional<std::string>(std::string_view)> domains;
    std::function<std::optional<std::string>(std::string_view,FindQuery)> find;
    std::function<std::optional<std::string>(std::string_view,FunctionQuery)> functions;
    std::function<std::optional<std::string>(std::string_view,std::string_view)> lookup;
};
void serve_catalog_mcp(std::istream&, std::ostream&, const ProjectBinding&);
void serve_verify_mcp(const CachedVerify&, std::istream&, std::ostream&, const ProjectBinding& projects={});
}
