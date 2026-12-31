#include "common/js/text.hpp"
#include "dynamic/inject_cpp.hpp"

#include <algorithm>
#include <array>

namespace anatomia::dynamic {
namespace {

bool matches(std::string_view name, std::optional<std::string_view> hint) {
    if (!hint || hint->empty()) {
        constexpr std::array<std::string_view, 10> kNames{
            "main",     "run",      "Run",      "loop",     "Loop",
            "gameLoop", "GameLoop", "mainLoop", "MainLoop", "tick"};
        return std::ranges::find(kNames, name) != kNames.end();
    }
    const auto lower = js::to_lower(name);
    const auto wanted = js::to_lower(*hint);
    return lower && wanted && (*lower == *wanted || lower->ends_with("::" + *wanted));
}

const AstNode* find_loop(const AstNode& body) {
    for (const auto* child : body.children) {
        if (!child) continue;
        const auto& kind = child->type;
        if (kind == "while_statement" || kind == "for_statement" || kind == "for_range_loop" ||
            kind == "do_statement") {
            if (const auto* nested = child->child_for_field_name("body")) {
                return nested;
            }
        }
    }
    return nullptr;
}
} // namespace

std::vector<MainLoopCandidate> detect_main_loop_candidates(
    std::span<const FunctionNode> functions, std::optional<std::string_view> main_loop_hint) {
    std::vector<MainLoopCandidate> result;
    for (const auto& fn : functions) {
        if (!fn.id || !matches(fn.name, main_loop_hint)) continue;
        const auto& range = fn.source_range;
        const auto* loop = fn.body_ast ? find_loop(*fn.body_ast) : nullptr;
        result.push_back({range.file_path, (loop ? loop->start_position.row : range.start.line) + 1,
                          loop ? loop->end_position.row : range.end.line, fn.name, *fn.id,
                          loop ? MainLoopCandidate::Precision::LoopBody
                               : MainLoopCandidate::Precision::Function});
    }
    return result;
}
} // namespace anatomia::dynamic
