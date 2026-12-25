#include "checks.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <filesystem>

namespace anatomia::contracts {
namespace {
bool digits(std::string_view value) {
    return !value.empty() &&
           std::ranges::all_of(value, [](char digit) { return digit >= '0' && digit <= '9'; });
}

// Match the Node Host predicate, including mapped IPv4 and optional numeric port.
bool loopback(std::string_view host) {
    const auto port = host.rfind(':');
    if (port != host.npos && !host.ends_with(']')) {
        if (!digits(host.substr(port + 1))) return false;
        host = host.substr(0, port);
    }
    if (host == "localhost" || host == "[::1]") return true;
    if (host.starts_with("[::ffff:") && host.ends_with(']')) {
        host.remove_prefix(8);
        host.remove_suffix(1);
    }
    if (!host.starts_with("127.")) return false;
    const auto parts = lapilli::text::split(host.substr(4), '.');
    return parts.size() == 3 && std::ranges::all_of(parts, [](const auto& part) {
               return part.size() <= 3 && digits(part);
           });
}
} // namespace

Verdict launch_host(bool local, std::string_view host) {
    if (!local || loopback(lapilli::text::ascii_lower(host))) return std::nullopt;
    return "non-loopback Host accepted";
}

// Only analyzed source can be served successfully.
Verdict source_target(bool ok, std::string_view reason, std::string_view repo,
                      std::span<const std::string> analyzed_files, std::string_view file) {
    if (!ok &&
        (reason == "not-analyzed" || reason == "invalid-request" || reason == "outside-repository"))
        return std::nullopt;
    const auto root = std::filesystem::absolute(lapilli::fs::from_utf8(repo)).lexically_normal();
    for (const auto& path : analyzed_files) {
        const auto full =
            std::filesystem::absolute(lapilli::fs::from_utf8(path)).lexically_normal();
        const auto relative = full.lexically_relative(root);
        if ((relative == "." ? "" : lapilli::fs::to_posix(relative)) == file) return std::nullopt;
    }
    return "unanalyzed source accepted";
}

// Require an existing graph anchor for each analyzed .hpp function.
Verdict cpp_header_analysis(std::span<const FileNode> files,
                            const std::function<bool(const AnchorId&)>& has_node) {
    for (const auto& file : files) {
        const auto extension = lapilli::fs::from_utf8(file.path).extension();
        if (!lapilli::text::ascii_iequals(lapilli::fs::to_utf8(extension), ".hpp")) continue;
        for (const auto& fn : file.functions) {
            if (!fn.id || !has_node(*fn.id))
                return "an analyzed header function is missing from the graph";
        }
    }
    return std::nullopt;
}
} // namespace anatomia::contracts
