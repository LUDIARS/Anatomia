#pragma once
#include "scene_replay.hpp"
#include <iosfwd>

namespace anatomia::knowledge {
// Isolated MCP stdio subset for the synthetic demo project, no overlays.
void serve_scene_mcp(SceneSource&, std::istream&, std::ostream&);
}
