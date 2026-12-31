#include "patterns/scan.hpp"

namespace anatomia::patterns::detail {
namespace {
std::string classify(scan::Matcher& matcher, const std::string& name) {
    if (matcher.test(name, "login|auth|signin|sign_in|account|credential", "i"))
        return "ログインサーバ";
    if (matcher.test(name, "rank|leaderboard|score", "i")) return "ランキングサーバ";
    if (matcher.test(name, "match|lobby|session|realtime|relay|room|multiplay|gameserver", "i"))
        return "ゲームサーバ";
    if (matcher.test(name, "error|report|crash|log|telemetry|analytics", "i"))
        return "ログ/解析サーバ";
    if (matcher.test(name,
                     "store|purchase|billing|iap|payment|shop|serialcode|unlockcode|redeem|coupon",
                     "i"))
        return "課金/コードサーバ";
    if (matcher.test(name, "asset|cdn|download|addressable", "i")) return "アセット配信サーバ";
    return "APIサーバ";
}

struct Location {
    std::string file;
    std::string path;
    std::string enclosing;
    std::size_t line = 0;
};
void declarations(Evidence& evidence, const Location& loc, const std::string& line, bool locator) {
    auto& matcher = evidence.matcher;
    auto& out = evidence.declarations;
    const auto& owner = loc.enclosing;
    if (!owner.empty() &&
        matcher.test(
            line,
            R"re(\bstatic\b[^;={(]*?(?:\b(?:Instance|GetInstance)\s*[{=(;]|\b(?:getInstance|instance)\s*\())re")) {
        out.push_back({{owner,
                        loc.file,
                        loc.line,
                        Kind::Singleton,
                        "static Instance accessor in " + owner,
                        {},
                        {}}});
    }
    const auto facade = matcher.first(line, R"re(\b(?:class|struct)\s+(\w*Facade)\b)re");
    if (facade) {
        const auto name = scan::group(*facade, 1);
        out.push_back({{name,
                        loc.file,
                        loc.line,
                        Kind::Facade,
                        "class " + name + " (facade-named)",
                        {},
                        {}}});
    }
    if (locator &&
        matcher.test(
            line,
            R"re(\b(?:public|internal|protected|private|static)\b[^;={(]*?\b(Resolve|Provide|GetService|Locate)\s*[<(])re")) {
        out.push_back({{owner.empty() ? loc.file : owner,
                        loc.file,
                        loc.line,
                        Kind::ServiceLocator,
                        "resolve method in " + loc.file,
                        {},
                        {}}});
    }
    const auto network = matcher.first(
        line,
        R"re(\b(?:class|struct)\s+(\w*(?:ApiClient|HttpClient|WebClient|RestClient|ServerClient|WebSocketClient|Gateway))\b)re");
    if (network) {
        const auto name = scan::group(*network, 1);
        out.push_back({{name,
                        loc.file,
                        loc.line,
                        Kind::Network,
                        "network client class " + name,
                        classify(matcher, name),
                        {}},
                       loc.path});
    } else if (
        !owner.empty() &&
        matcher.test(
            line,
            R"re(\b(?:UnityWebRequest|HttpClient|HttpRequestMessage|ClientWebSocket|WebSocket|TcpClient|UdpClient|WebRequest|RestClient|DownloadHandler|UploadHandler|GrpcChannel|XMLHttpRequest)\b|\bSystem\.Net\b|\bfetch\s*\(|\baxios\b)re")) {
        out.push_back({{owner,
                        loc.file,
                        loc.line,
                        Kind::Network,
                        "uses networking API in " + owner,
                        classify(matcher, owner + " " + loc.file),
                        {}},
                       loc.path});
    }
    for (
        const auto* pattern :
        {R"re(\b(?:Register(?:Type|Singleton|Scoped|Transient)?|AddSingleton|AddScoped|AddTransient|Bind)\s*<\s*([A-Za-z_]\w*)\s*,\s*([A-Za-z_]\w*)\s*>)re",
         R"re(\bBind\s*<\s*([A-Za-z_]\w*)\s*>\s*\([^)]*\)\s*\.\s*To\s*<\s*([A-Za-z_]\w*)\s*>)re"}) {
        for (const auto& match : matcher.all(line, pattern))
            evidence.aliases.emplace_back(scan::group(match, 1), scan::group(match, 2));
    }
}

void each_line(scan::Matcher& matcher, const ScanFile& file, const std::string& rel,
               const auto& visit) {
    if (file.text.empty()) return;
    Location loc{rel, file.path, {}};
    auto lines = lapilli::text::split(file.text, '\n');
    for (auto& line : lines)
        if (line.ends_with('\r')) line.pop_back();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto& line = lines.at(i);
        const auto match =
            matcher.first(line, R"re(\b(?:class|struct|interface)\s+([A-Za-z_]\w*))re");
        if (match) loc.enclosing = scan::group(*match, 1);
        loc.line = i + 1;
        const std::string_view next =
            i + 1 < lines.size() ? std::string_view(lines.at(i + 1)) : std::string_view{};
        visit(loc, line, next);
    }
}
void sources(Evidence& evidence, const ScanFile& file, const std::string& rel) {
    auto& matcher = evidence.matcher;
    const auto locator = matcher.test(rel, R"re(locator|servicelocator|container)re", "i");
    each_line(
        matcher, file, rel,
        [&](const Location& loc, const std::string& line, std::string_view next) {
            declarations(evidence, loc, line, locator);
            const auto text = matcher.test(next, R"(^\s*\.)") ? line + std::string(next) : line;
            const auto collect = [&](std::string_view pattern, const std::string& action) {
                for (const auto& item : matcher.all(text, pattern)) {
                    evidence.uses.push_back(
                        {scan::group(item, 1), action, file.path, loc.line, loc.enclosing});
                }
            };
            collect(R"re(\b([A-Z]\w*)\s*\.(?:Instance|GetInstance|getInstance)\b)re", "reads");
            collect(R"re(\b([A-Z]\w*)\s*\.(?:Resolve|Provide|GetService|Locate)\s*[<(])re",
                    "calls");
            collect(R"re(\b(\w*Facade)\s*\.\s*[A-Za-z_]\w*)re", "calls");
        });
}
} // namespace

void gather(Evidence& evidence, std::span<const ScanFile> files, std::string_view repo) {
    for (const auto& file : files) sources(evidence, file, scan::relative(repo, file.path));
    Names clients;
    lapilli::OrderedMap<std::string, std::string> tokens;
    for (const auto& decl : evidence.declarations) {
        if (decl.item.kind != Kind::Network) continue;
        clients.insert(decl.item.name);
        tokens.set(decl.item.name, decl.item.name);
    }
    for (const auto& [alias, client] : evidence.aliases)
        if (clients.contains(client)) tokens.set(alias, client);
    if (tokens.empty()) return;
    const auto pattern = "\\b(" + lapilli::text::js_join(tokens.keys(), "|") + ")\\b";
    auto& matcher = evidence.matcher;
    for (const auto& file : files) {
        each_line(
            matcher, file, "", [&](const Location& loc, const std::string& line, std::string_view) {
                for (const auto& item : matcher.all(line, pattern)) {
                    const auto name = scan::group(item, 1);
                    if (matcher.test(line, "\\b(?:class|struct|interface)\\s+" + name + "\\b"))
                        continue;
                    const auto* concrete = tokens.get(name);
                    if (concrete)
                        evidence.network_refs.push_back(
                            {*concrete, "calls", file.path, loc.line, loc.enclosing});
                }
            });
    }
}
} // namespace anatomia::patterns::detail
