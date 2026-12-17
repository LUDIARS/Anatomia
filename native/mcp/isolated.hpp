#pragma once
#include "../cache/git_verify.hpp"
#include <map>
#include "../knowledge/scene_mcp.hpp"

namespace anatomia::mcp {
// Trusted launcher input for a disposable, single-project directory.
// Index digest and staged blob IDs must come from the same Git index.
struct Pins {
    std::string index_sha256, model, embedding;
    std::map<std::string,std::string> blobs;
    std::string registry_sha256, project;
};

// The callback only sees the pinned bytes. A dirty session never rebinds.
using Verify = std::function<std::optional<std::string>(std::string_view)>;
struct Operations {
    Verify verify;
    std::function<std::optional<std::string>()> analyze;
    knowledge::ProjectBinding projects;
};
[[nodiscard]] Operations isolated_session(Pins pins);
}
