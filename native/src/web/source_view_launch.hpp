#pragma once

#include "web/source_view_target.hpp"

#include <lapilli/process.hpp>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::web {

// The viewer and font come from the server's own environment, never from a request.
struct SourceViewerConfig {
    std::string bin;
    std::string font;
    std::optional<int> font_size;
};

// Start argv[0] detached from this server, or return Node's spawn error message.
using StartViewer = std::function<std::optional<std::string>(const std::vector<std::string>&)>;

// Tests replace either part before the first request.
struct SourceViewerHost {
    std::function<lapilli::process::EnvList()> environment = lapilli::process::current_environment;
    StartViewer start = start_detached();

    // A launcher which uses no shell, inherits no descriptor and collects the viewers that
    // have ended whenever it starts another one.
    [[nodiscard]] static StartViewer start_detached();
};

// Check that the configured viewer and font exist. Nothing is guessed.
[[nodiscard]] SourceViewResult<SourceViewerConfig> load_source_viewer_config(
    const lapilli::process::EnvList& env);
// The complete argument vector, starting with the program.
[[nodiscard]] std::vector<std::string> source_viewer_argv(const SourceViewerConfig& config,
                                                          const SourceTarget& target);
// Open the target on this machine's desktop. Success means the process has started.
[[nodiscard]] SourceViewResult<std::monostate> launch_source_viewer(
    const SourceViewerConfig& config, const SourceTarget& target, const StartViewer& start);

} // namespace anatomia::web
