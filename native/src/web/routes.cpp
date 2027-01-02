#include "routes.hpp"

#include "request_usage.hpp"
#include "source_view_request.hpp"
#include "web/routes/app.hpp"

#include <lapilli/url.hpp>

#include <array>
#include <optional>
#include <utility>

namespace anatomia::web {
namespace {
constexpr std::array kRoutes{
#include "route_table.inc"
};

std::optional<std::string_view> panel_asset(std::string_view path) {
#include "panel_assets.inc"
    return std::nullopt;
}

bool path_matches(std::string_view pattern, std::string_view path) noexcept {
    for (;;) {
        const auto slash = pattern.find('/');
        const auto separator = path.find('/');
        const auto part = pattern.substr(0, slash);
        const auto actual = path.substr(0, separator);
        if (part.starts_with(':') ? actual.empty() : part != actual) return false;
        if (slash == std::string_view::npos || separator == std::string_view::npos)
            return slash == std::string_view::npos && separator == std::string_view::npos;
        pattern.remove_prefix(slash + 1);
        path.remove_prefix(separator + 1);
    }
}
} // namespace

std::span<const RouteView> routes() noexcept { return kRoutes; }

std::string request_path(std::string_view raw) {
    // Hono uses decodeURI on the path. Preserve escaped separators and escaped percent signs.
    if (raw.find('%') == std::string_view::npos) return std::string(raw);
    std::string path;
    while (!raw.empty()) {
        if (raw.front() == '%' && raw.size() >= 3) {
            const auto decoded = lapilli::url::percent_decode(raw.substr(0, 3));
            if (decoded.size() == 1 &&
                std::string_view(";/?:@&=+$,#%").find(decoded.front()) == std::string_view::npos) {
                path.append(decoded);
                raw.remove_prefix(3);
                continue;
            }
        }
        path.push_back(raw.front());
        raw.remove_prefix(1);
    }
    return path;
}

RouteView match_route(std::string_view method, std::string_view path) noexcept {
    const auto verb = method == "HEAD" ? "GET" : method;
    for (const auto& route : kRoutes) {
        if (route.method == verb && path_matches(route.path, path)) return route;
    }
    return {};
}

lapilli::http::ServerResponse dispatch(RouteView route, const lapilli::http::ServerRequest& request,
                                       App* app) {
    if (route.path.empty())
        return Response::text(404, "404 Not Found", "text/plain; charset=UTF-8");
    if (auto asset = panel_asset(route.path)) {
        const auto type =
            route.path == "/" ? "text/html; charset=UTF-8" : "text/javascript; charset=utf-8";
        return Response::text(200, std::string(*asset), type);
    }
    if (app) {
        if (route.path == "/api/request-usage") return request_usage_report(request);
        if (auto response = invoke_route(request.method, route.path, request, *app))
            return std::move(*response);
    } else if (route.path == "/api/projects/:id/source-view/launch") {
        // The route itself refuses first. Without a project source the refusal still applies.
        if (auto refusal = launch_refusal(request)) return std::move(*refusal);
    }
    // A route outside its table, or a server without a project source.
    return Response::text(501, R"({"error":"Not Implemented"})", "application/json");
}

} // namespace anatomia::web
