#pragma once
#include "../cache/git_verify.hpp"
#include <map>
#include <vector>
#include "../knowledge/scene_mcp.hpp"

namespace anatomia::mcp {
// Trusted launcher input for one project in a disposable directory.
// Index digest and staged blob IDs must come from the same Git index.
struct Pins {
    std::string index_sha256, model, embedding;
    std::map<std::string,std::string> blobs;
    std::string registry_sha256, project;
    // Optional comparison against ProjectManager.fingerprint, not an authority.
    std::string fingerprint;
};

// The callback only sees the pinned bytes. A dirty session never rebinds.
[[nodiscard]] knowledge::ProjectBinding isolated_session(const std::vector<Pins>& inputs);
}
