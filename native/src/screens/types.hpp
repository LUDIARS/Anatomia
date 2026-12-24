// Domain: domain-modeling
#pragma once

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::screens {

enum class ScreenStack { Web, Unity, Native };
enum class ScreenKind { Page, View, Panel, Dialog, Menu, Hud, Scene };

// Screen identity, classification and outgoing composition and navigation links.
struct ScreenNode {
    std::string name;
    std::string file; // Empty for a LoadScene target without a declaration.
    std::size_t line = 0;
    ScreenKind kind;
    ScreenStack stack;
    std::optional<std::string> route;
    std::vector<std::string> contains;
    std::optional<std::vector<std::string>> contains_qualified;
    std::vector<std::string> navigates_to;
    std::string reason;
    std::vector<std::string> domains;
};

// Detected screens with stack, kind and edge totals.
struct ScreenGraph {
    struct Summary {
        std::size_t total = 0;
        lapilli::OrderedMap<std::string, std::size_t> by_stack;
        lapilli::OrderedMap<std::string, std::size_t> by_kind;
        std::size_t edges = 0;
    };

    std::vector<ScreenNode> screens;
    Summary summary;
};

} // namespace anatomia::screens
