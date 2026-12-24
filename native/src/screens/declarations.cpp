#include "screens/scan.hpp"

#include <array>

namespace anatomia::screens::detail {
namespace {
using Kind = ScreenKind;
using Stack = ScreenStack;

std::optional<Kind> kind_of(std::string_view name) {
    if (name.ends_with("Page")) return Kind::Page;
    if (name.ends_with("View") || name.ends_with("Screen")) return Kind::View;
    if (name.ends_with("Panel")) return Kind::Panel;
    if (name.ends_with("Dialog") || name.ends_with("Modal") || name.ends_with("Window") ||
        name.ends_with("Popup"))
        return Kind::Dialog;
    if (name.ends_with("Menu")) return Kind::Menu;
    if (name.ends_with("HUD") || name.ends_with("Overlay")) return Kind::Hud;
    return std::nullopt;
}

Stack stack_for(const std::string& file) {
    const auto path = lapilli::text::ascii_lower(file);
    for (const auto* suffix : {".ts", ".tsx", ".js", ".jsx", ".vue"})
        if (path.ends_with(suffix)) return Stack::Web;
    return path.ends_with(".cs") ? Stack::Unity : Stack::Native;
}

std::string file_route(scan::Matcher& matcher, const std::string& rel) {
    const auto app = matcher.first(rel, R"((?:^|\/)app\/(.*)\/page\.(?:t|j)sx?$)");
    if (app) return "/" + scan::group(*app, 1);
    if (matcher.test(rel, R"((?:^|\/)app\/page\.(?:t|j)sx?$)")) return "/";
    const auto page = matcher.first(rel, R"((?:^|\/)pages\/(.*)\.(?:t|j)sx$)");
    if (!page) return "/";
    auto path = scan::group(*page, 1);
    if (path.ends_with("/index")) path.resize(path.size() - 6);
    return path == "index" ? "/" : "/" + path;
}

std::string pascal(std::string_view text) {
    std::string result;
    bool start = true;
    for (const auto c : text) {
        const bool lower = c >= 'a' && c <= 'z';
        if (lower || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            result += start && lower ? static_cast<char>(c - 'a' + 'A') : c;
            start = false;
        } else
            start = true;
    }
    return result;
}

struct WebFile {
    std::string primary;
    std::string base;
    bool next = false;
    std::optional<Kind> dir;
    std::string route;
};

WebFile web_file(scan::Matcher& matcher, const std::string& path, const std::string& text) {
    WebFile web;
    web.next = matcher.test(
        path, R"((^|\/)app\/.*page\.(t|j)sx?$|(^|\/)pages\/(?!_app|_document|api\/).+\.(t|j)sx$)");
    if (matcher.test(path, R"((^|\/)pages\/)"))
        web.dir = Kind::Page;
    else if (matcher.test(path, R"((^|\/)(views|screens)\/)"))
        web.dir = Kind::View;
    auto primary = matcher.first(text, R"re(\bexport\s+default\s+(?:function\s+)?([A-Z]\w*))re");
    if (primary) web.primary = scan::group(*primary, 1);
    auto base = lapilli::text::split(path, '/').back();
    if (matcher.test(base, R"(\.(t|j)sx?$)")) base.resize(base.rfind('.'));
    web.base = pascal(base);
    web.route = file_route(matcher, path);
    return web;
}

void add(Inventory& inv, const ScanFile& file, const std::string& path, const std::string& name,
         std::size_t line, Kind kind, Stack stack, const std::string& reason) {
    inv.declarations.push_back(
        {file.path, {name, path, line, kind, stack, {}, {}, {}, {}, reason, {}}});
}

void scan_web(Inventory& inv, const ScanFile& file, const std::string& path,
              const std::vector<std::string>& lines) {
    auto& matcher = inv.matcher;
    const auto web = web_file(matcher, path, file.text);
    constexpr std::array<std::string_view, 5> kDecls{
        R"re(\bexport\s+default\s+function\s+([A-Z]\w*))re",
        R"re(\bexport\s+function\s+([A-Z]\w*))re", R"re(\bfunction\s+([A-Z]\w*)\s*\()re",
        R"re(\b(?:export\s+)?const\s+([A-Z]\w*)\s*[:=])re",
        R"re(\b(?:export\s+default\s+)?class\s+([A-Z]\w*))re"};
    bool found = false;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        for (const auto pattern : kDecls) {
            const auto match = matcher.first(lines.at(i), pattern);
            if (!match) continue;
            const auto name = scan::group(*match, 1);
            if (!matcher.test(name, "[a-z]")) continue;
            const bool primary = name == web.primary || name == web.base;
            const bool suffix = matcher.test(name, R"re((Page|View|Screen)$)re");
            const bool location = (web.next || web.dir.has_value()) && primary;
            if (!suffix && !location) continue;
            const auto kind =
                kind_of(name).value_or(web.next ? Kind::Page : web.dir.value_or(Kind::View));
            std::string reason;
            if (suffix)
                reason = "web component name " + name;
            else if (web.next)
                reason = "Next file route " + web.route;
            else
                reason = web.dir == Kind::Page ? "primary component under pages dir"
                                               : "primary component under views/screens dir";
            add(inv, file, path, name, i + 1, kind, Stack::Web, reason);
            if ((web.next || web.dir == Kind::Page) && primary)
                inv.routes.set(normalized(web.route), name);
            if (location) found = true;
            break;
        }
    }
    if (web.next && !found && web.primary.empty()) {
        const auto base = pascal(web.route);
        const auto name = (base.empty() ? "Index" : base) + "Page";
        add(inv, file, path, name, 1, Kind::Page, Stack::Web,
            "Next file route " + web.route + " (anonymous default export)");
        inv.routes.set(normalized(web.route), name);
    }
}
} // namespace

std::string normalized(std::string_view route) {
    auto key = lapilli::text::js_trim(route.substr(0, route.find_first_of("?#")));
    const auto first = key.find_first_not_of('/');
    if (first == std::string::npos) return {};
    return key.substr(first, key.find_last_not_of('/') - first + 1);
}

void inspect(Inventory& inv, const ScanFile& file, const std::string& path) {
    if (file.text.empty()) return;
    auto lines = lapilli::text::split(file.text, '\n');
    for (auto& line : lines)
        if (line.ends_with('\r')) line.pop_back();
    const auto stack = stack_for(file.path);
    if (stack == Stack::Web)
        scan_web(inv, file, path, lines);
    else {
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const auto decl =
                inv.matcher.first(lines.at(i), R"re(\b(?:class|struct)\s+([A-Z]\w*))re");
            if (!decl) continue;
            const auto name = scan::group(*decl, 1);
            if (inv.matcher.test(
                    name,
                    R"re((Page|View|Screen|Panel|Window|Dialog|Modal|Popup|Menu|HUD|Overlay)$)re"))
                add(inv, file, path, name, i + 1, kind_of(name).value_or(Kind::View), stack,
                    "game UI class " + name);
        }
    }
    for (
        const auto* pattern :
        {R"re(<Route\b[^>]*?\bpath\s*=\s*[`'"]([^`'"]+)[`'"][^>]*?\belement\s*=\s*\{?\s*<\s*([A-Z]\w*))re",
         R"re(\bpath\s*:\s*[`'"]([^`'"]+)[`'"][\s\S]{0,160}?(?:element\s*:\s*(?:<\s*)?([A-Z]\w*)|component\s*:\s*([A-Z]\w*)))re"}) {
        for (const auto& item : inv.matcher.all(file.text, pattern)) {
            auto component = scan::group(item, 2);
            if (component.empty()) component = scan::group(item, 3);
            if (!component.empty()) inv.routes.set(normalized(scan::group(item, 1)), component);
        }
    }
    auto& nav = inv.navigation[file.path];
    for (
        const auto* pattern :
        {R"re(\bnavigate\s*\(\s*[`'"]([^`'"]+)[`'"])re",
         R"re(\b(?:router|history|nav)\s*\.\s*(?:push|replace|navigate)\s*\(\s*[`'"]([^`'"]+)[`'"])re",
         R"re(<(?:Link|NavLink|Navigate|Redirect)\b[^>]*?\b(?:to|href)\s*=\s*[`'"]([^`'"]+)[`'"])re",
         R"re(\bredirect\s*\(\s*[`'"]([^`'"]+)[`'"])re"}) {
        for (const auto& item : inv.matcher.all(file.text, pattern))
            nav.insert(scan::group(item, 1));
    }
    for (const auto& item :
         inv.matcher.all(file.text, R"re(\bLoadScene(?:Async)?\s*\(\s*[`'"]([^`'"]+)[`'"])re")) {
        const auto scene = scan::group(item, 1);
        nav.insert(scene);
        inv.scenes.insert(scene);
    }
}
} // namespace anatomia::screens::detail
