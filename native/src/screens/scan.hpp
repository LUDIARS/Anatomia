#pragma once

#include "frameworks/scan_text.hpp"
#include "screens/detect.hpp"

#include <map>
#include <set>

namespace anatomia::screens::detail {
namespace scan = frameworks::scan;
using Names = std::set<std::string, lapilli::text::JsLess>;
struct Decl {
    std::string file;
    ScreenNode node;
};
struct Inventory {
    scan::Matcher matcher;
    std::vector<Decl> declarations;
    lapilli::OrderedMap<std::string, std::string> routes;
    std::map<std::string, Names> navigation;
    Names scenes;
};
// Collect declarations, file routes and navigation targets in the source order.
void inspect(Inventory& inventory, const ScanFile& file, const std::string& path);
// Normalize the route for the reverse lookup.
[[nodiscard]] std::string normalized(std::string_view route);
// Resolve child references through JSX imports and class name references.
void compose(Inventory& inventory, std::span<const ScanFile> files);
} // namespace anatomia::screens::detail
