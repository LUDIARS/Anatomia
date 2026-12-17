#include "target.hpp"
#include <array>
#include <optional>

namespace anatomia::dag {
std::expected<Replacement,TargetError>
resolve_replacement(std::span<const ScopedSource> scope, std::string_view patch) {
    constexpr auto unsupported=std::unexpected(TargetError::unsupported);
    if (patch.size()>4096) return unsupported;
    std::array<std::string_view,6> lines;
    for (auto& line:lines) {
        auto end=patch.find('\n');
        if (end==patch.npos) return unsupported;
        line=patch.substr(0,end);
        patch.remove_prefix(end+1);
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.empty() || line.find_first_of("\r\0",0,2)!=line.npos) return unsupported;
    }
    if (!patch.empty() || !lines[1].starts_with("--- a/") || !lines[2].starts_with("+++ b/") ||
        lines[3]!="@@ -1 +1 @@" || !lines[4].starts_with('-') || !lines[5].starts_with('+'))
        return unsupported;
    const auto target=lines[2].substr(6);
    if (target!=lines[1].substr(6) || !target.ends_with(".cpp") ||
        target.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/_-.")!=target.npos ||
        target.starts_with('/') || target.contains("//") || target.starts_with("./") ||
        target.contains("/./") || target.contains("..")) return unsupported;
    std::optional<std::size_t> selected;
    for (std::size_t i=0;i<scope.size();++i) {
        if (scope[i].path!=target) continue;
        if (selected) return std::unexpected(TargetError::ambiguous);
        selected=i;
    }
    if (!selected) return std::unexpected(TargetError::unknown);
    const auto& file=scope[*selected];
    if (lines[0]!="diff --git a/"+file.path+" b/"+file.path) return unsupported;
    if (file.bytes!=std::string(lines[4].substr(1))+"\n") return std::unexpected(TargetError::stale);
    if (lines[4].substr(1)==lines[5].substr(1)) return std::unexpected(TargetError::unchanged);
    return Replacement{*selected,std::string(lines[5].substr(1))};
}
}
