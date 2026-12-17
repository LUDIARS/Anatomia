#pragma once
#include "scene_replay.hpp"
#include <iosfwd>
#include <functional>

namespace anatomia::knowledge {
// Isolated MCP stdio subset for the synthetic demo project, no overlays.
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
struct ProjectBinding {
    std::string selected="demo";
    std::function<std::optional<std::string>(std::string_view,std::optional<std::string_view>)> request;
    CachedAnalysis list;
    std::function<std::optional<std::string>(std::string_view)> domains;
    std::function<std::optional<std::string>(std::string_view,FindQuery)> find;
};
void serve_catalog_mcp(std::istream&, std::ostream&, const ProjectBinding&);
void serve_verify_mcp(const CachedVerify&, std::istream&, std::ostream&, const ProjectBinding& projects={});
}
