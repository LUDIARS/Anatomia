#include "../scene_mcp.hpp"
#include <iostream>

namespace {
using namespace anatomia::knowledge;
#include "scenes.inc"
#include "replay.inc"
#include "chain.inc"
#include "revision.inc"

// Only the process launcher chooses the synthetic data. The MCP caller
// cannot inject paths, trusted evidence or a replacement head.
struct Fixture final : SceneSource {
    SceneAuthority authority{"demo",full_log,full_ref.generation.head,full_ref.generation.source_revision,{}};
    Snapshot files = full;
    bool conflict = false;
    unsigned observations = 0;

    bool select(std::string_view name) {
        if (name == "full") return true;
        if (name == "clear" || name == "replace" || name == "restore" || name == "old") {
            authority.log += clear_line;
            authority.committed_head = clear_ref.generation.head;
            files = clear_snapshot;
            if (name == "clear") return true;
            authority.log += replace_line;
            authority.committed_head = replace_ref.generation.head;
            files = replace_snapshot;
            if (name == "replace") return true;
            authority.log += restore_line;
            authority.committed_head = restore_ref.generation.head;
            files = name == "old" ? full : restore_snapshot;
        } else if (name == "partial") files = rehashed;
        else if (name == "missing") files.files.pop_back();
        else if (name == "truncated") authority.log.pop_back();
        else if (name == "unsupported") {
            authority.log = unsupported_log;
            authority.committed_head = unsupported_head;
        } else if (name == "unverified") authority.committed_head.clear();
        else if (name == "mismatch") authority.source_revision = edit_code.source_revision;
        else if (name == "conflict") conflict = true;
        else if (name == "edit") {
            authority = {"demo",base_line+literal_line+edit_line,edit_ref.generation.head,
                         edit_code.source_revision,{base_code,literal_code,edit_code}};
            files = edit_snapshot;
        } else return false;
        return true;
    }
    std::optional<SceneAuthority> observe() override {
        if (conflict && ++observations == 2) select("restore");
        return authority;
    }
    std::optional<std::string> artifact(std::string_view path) override {
        if (path == "manifest.json") return files.ownership_manifest;
        for (const auto& f : files.files) if (f.path == path) return f.bytes;
        return std::nullopt;
    }
};
}

int main(int argc, char** argv) {
    Fixture store;
    if (argc != 3 || std::string_view(argv[1]) != "--fixture" || !store.select(argv[2])) return 2;
    serve_scene_mcp(store,std::cin,std::cout);
}
