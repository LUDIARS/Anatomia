#include "screens/scan.hpp"

namespace anatomia::screens::detail {
namespace {
using Modules = std::map<std::string, std::vector<const ScreenNode*>>;
using Imports = std::map<std::string, const ScreenNode*>;

std::string module_key(std::string path) {
    std::ranges::replace(path, '\\', '/');
    for (const auto* suffix : {".ts", ".tsx", ".js", ".jsx", ".mjs", ".cjs", ".vue"}) {
        if (path.ends_with(suffix)) return path.substr(0, path.rfind('.'));
    }
    return path;
}
std::string resolve(std::string file, const std::string& spec) {
    std::ranges::replace(file, '\\', '/');
    auto parts = lapilli::text::split(file, '/');
    if (!parts.empty()) parts.pop_back();
    if (parts.empty()) parts.emplace_back();
    for (const auto& segment : lapilli::text::split(spec, '/')) {
        if (segment.empty() || segment == ".") continue;
        if (segment == "..") {
            if (!parts.empty()) parts.pop_back();
        } else
            parts.push_back(segment);
    }
    return module_key(lapilli::text::js_join(parts, "/"));
}
std::vector<std::pair<std::string, std::string>> bindings(scan::Matcher& matcher,
                                                          const std::string& clause) {
    std::vector<std::pair<std::string, std::string>> result;
    auto rest = lapilli::text::to_utf16(clause);
    const auto named = matcher.first(clause, R"(\{([^}]*)\})");
    if (named) rest.erase(named->index, named->text.size());
    const auto star = matcher.first(lapilli::text::to_utf8(rest), R"(\*\s+as\s+\w+)");
    if (star) rest.erase(star->index, star->text.size());
    std::ranges::replace(rest, u',', u' ');
    const auto name = lapilli::text::js_trim(lapilli::text::to_utf8(rest));
    if (matcher.test(name, R"(^[A-Za-z_$][\w$]*$)")) result.emplace_back(name, "default");
    if (!named) return result;
    for (const auto& part : lapilli::text::split(scan::group(*named, 1), ',')) {
        const auto match =
            matcher.first(part, R"(^\s*(?:type\s+)?([\w$]+)(?:\s+as\s+([\w$]+))?\s*$)");
        if (!match) continue;
        const auto local = scan::group(*match, 2);
        const auto exported = scan::group(*match, 1);
        result.emplace_back(local.empty() ? exported : local, exported);
    }
    return result;
}
Imports imports(scan::Matcher& matcher, const std::string& text, const std::string& file,
                const Modules& modules) {
    Imports result;
    for (const auto& match :
         matcher.all(text, R"re(import\s+(?:type\s+)?([^;'"]*?)\s+from\s+["']([^"']+)["'])re")) {
        const auto spec = scan::group(match, 2);
        if (!spec.starts_with('.')) continue;
        const auto path = resolve(file, spec);
        auto it = modules.find(path);
        if (it == modules.end()) it = modules.find(path + "/index");
        if (it == modules.end()) continue;
        for (const auto& [local, exported] : bindings(matcher, scan::group(match, 1))) {
            if (exported == "default") {
                if (it->second.size() == 1) result.try_emplace(local, it->second.front());
            } else {
                for (const auto* node : it->second)
                    if (node->name == exported) result.try_emplace(local, node);
            }
        }
    }
    return result;
}
std::string boundary_pattern(const std::string& name) {
    std::string pattern = "\\b";
    constexpr std::string_view kSpecial = R"(.*+?^${}()|[]\)";
    for (auto c : name) {
        if (kSpecial.contains(c)) pattern += '\\';
        pattern += c;
    }
    return pattern + "\\b";
}
} // namespace

void compose(Inventory& inv, std::span<const ScanFile> files) {
    std::map<std::string, const std::string*> text;
    for (const auto& file : files) text[file.path] = &file.text;
    Modules modules;
    auto names = inv.scenes;
    std::map<std::string, Names> own;
    for (const auto& decl : inv.declarations) {
        modules[module_key(decl.file)].push_back(&decl.node);
        names.insert(decl.node.name);
        own[decl.file].insert(decl.node.name);
    }
    std::map<std::string, std::string> routes;
    for (const auto& [route, name] : inv.routes) routes[name] = route;
    for (auto& [file, node] : inv.declarations) {
        const auto& source = *text.at(file);
        const auto& self = own.at(file);
        Names children;
        Names qualified;
        if (node.stack == ScreenStack::Web) {
            const auto refs = imports(inv.matcher, source, file, modules);
            for (const auto& tag : inv.matcher.all(source, R"re(<([A-Z]\w*)[\s/>])re")) {
                const auto child = scan::group(tag, 1);
                const auto it = refs.find(child);
                if (it != refs.end() && !self.contains(it->second->name)) {
                    children.insert(it->second->name);
                    qualified.insert(it->second->file + "#" + it->second->name);
                } else if (names.contains(child) && !self.contains(child))
                    children.insert(child);
            }
        } else {
            for (const auto& name : names)
                if (!self.contains(name) && inv.matcher.test(source, boundary_pattern(name)))
                    children.insert(name);
        }
        Names navigation;
        for (const auto& target : inv.navigation[file]) {
            auto destination = names.contains(target)
                                   ? target
                                   : inv.routes.get_copy(normalized(target)).value_or(target);
            if (!self.contains(destination)) navigation.insert(destination);
        }
        const auto route = routes.find(node.name);
        if (route != routes.end() && !route->second.empty()) {
            node.route = "/" + route->second;
            node.kind = ScreenKind::Page;
        }
        node.contains.assign(children.begin(), children.end());
        if (!qualified.empty()) node.contains_qualified.emplace(qualified.begin(), qualified.end());
        node.navigates_to.assign(navigation.begin(), navigation.end());
    }
}
} // namespace anatomia::screens::detail
