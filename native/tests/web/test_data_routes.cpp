// Replays the integral, pattern, cost, cache and data requests which Node has answered.
#include "../fs/test_tree.hpp"
#include "../obs/support.hpp"
#include "core/analyze.hpp"
#include "cost/feed.hpp"
#include "domains/core/card.hpp"
#include "dynamic/record/ingest.hpp"
#include "project/manager.hpp"
#include "web/routes.hpp"
#include "web/routes/app.hpp"
#include "web/routes/data.hpp"

#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

namespace anatomia::web {
namespace {
namespace disk = std::filesystem;
using fs::test::TestTree;
using lapilli::Json;
constexpr std::string_view kPlace = "<CASE>";

Json golden(const std::string& name) {
    const auto path = lapilli::fs::from_utf8(__FILE__).parent_path().parent_path() / "golden/07" /
                      lapilli::fs::from_utf8(name);
    return lapilli::json::parse(lapilli::fs::read_file_or_throw(path, 1U << 24));
}

std::string swap_all(std::string text, std::string_view from, std::string_view to) {
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
    return text;
}

// The recorder hides the measured time and the temporary directory.
std::string masked(std::string text, const TestTree& tree) {
    text = swap_all(std::move(text), tree.root(), kPlace);
    constexpr std::string_view kKey = R"("elapsedMs":)";
    if (const auto at = text.find(kKey); at != std::string::npos) {
        const auto start = at + kKey.size();
        const auto end = text.find_first_not_of("0123456789.", start);
        text.replace(start, end - start, R"("<TIME>")");
    }
    return text;
}

// The working directory and the variables of one recorded server.
class Box {
public:
    Box(const Json& base, const Json& item) : names_(item.at("env")) {
        put(base);
        put(item.at("files"));
        // The recorder names the project by a relative path, which its hashes include.
        auto registry = Json::parse(
            lapilli::fs::read_file_or_throw(tree.file("home/projects.json"), lapilli::unlimited));
        registry.at("projects").at(0).at("rootPath") = "market";
        tree.write("home/projects.json", registry.dump());
        names_["ANATOMIA_HOME"] = std::string{kPlace} + "/home";
        for (const auto& [name, value] : names_.items())
            obs::test::set_env(name.c_str(),
                               swap_all(value.get<std::string>(), kPlace, tree.root()));
        cost::reset_cost_feed();
        disk::current_path(tree.root());
    }
    ~Box() {
        std::error_code ignored;
        disk::current_path(start_, ignored);
        for (const auto& [name, value] : names_.items()) {
#ifdef _WIN32
            ::_putenv_s(name.c_str(), "");
#else
            ::unsetenv(name.c_str());
#endif
        }
    }
    Box(const Box&) = delete;
    Box& operator=(const Box&) = delete;

    void put(const Json& files) const {
        for (const auto& [name, text] : files.items()) {
            auto root = tree.root();
            if (name == "home/projects.json") {
                const auto quoted = lapilli::json::stringify(Json(root));
                root = quoted.substr(1, quoted.size() - 2);
            }
            tree.write(name, swap_all(text.get<std::string>(), kPlace, root));
            if (name.ends_with(".sh"))
                disk::permissions(tree.file(name), disk::perms::owner_exec,
                                  disk::perm_options::add);
        }
    }

    TestTree tree;

private:
    Json names_;
    disk::path start_ = disk::current_path();
};

void install_trace(App& app, const Json& events, const core::AnalysisContext& context) {
    std::string lines;
    for (const auto& event : events) lines += event.dump() + "\n";
    const auto parsed = dynamic::parse_trace_jsonl(lines);
    LAPILLI_CHECK(parsed);
    const auto cards = dynamic::cards_from_domains(*context.domains);
    app.install(std::make_shared<TraceState>(
        TraceState{dynamic::trace_source_from_events(*parsed, cards)}));
}

Response answer(App& app, const Json& row) {
    lapilli::http::ServerRequest request;
    request.method = row.at("method").get<std::string>();
    request.target = row.at("path").get<std::string>();
    const auto mark = request.target.find('?');
    request.path = request.target.substr(0, mark);
    if (mark != std::string::npos) request.query = request.target.substr(mark + 1);
    if (row.contains("body")) request.body = row.at("body").get<std::string>();
    try {
        return dispatch(match_route(request.method, request.path), request, &app);
    } catch (const std::exception&) {
        // The server answers every exception this way.
        return Response::text(500, "Internal Server Error", "text/plain; charset=UTF-8");
    }
}

void check(const Response& actual, const Json& row, const TestTree& tree, const std::string& name) {
    if (!row.contains("text")) {
        LAPILLI_CHECK_EQ(actual.status, row.at("status").get<int>());
        return;
    }
    const auto text = masked(actual.body, tree);
    const auto expected = row.at("text").get<std::string>();
    const auto type = lapilli::http::header_value(actual.headers, "content-type").value_or("");
    if (actual.status == row.at("status") && text == expected && row.at("type") == type) return;
    const auto at =
        static_cast<std::size_t>(std::ranges::mismatch(text, expected).in1 - text.begin());
    const auto start = at - std::min<std::size_t>(at, 80);
    std::cerr << name << ": " << row.at("method") << ' ' << row.at("path") << ' '
              << row.value("body", "") << "\n  native " << actual.status << ' ' << type << ' '
              << text.substr(start, 240) << "\n  node   " << row.at("status") << ' '
              << row.at("type") << ' ' << expected.substr(start, 240) << '\n';
    throw lapilli::test::Failure("a response differs from Node");
}

void replay(const Json& base, const Json& item) {
    const Box box{base, item};
    project::ProjectManager manager;
    ContextSource::Context single;
    if (item.at("single") == true) {
        auto context = core::analyze("market");
        LAPILLI_CHECK(context);
        single = std::make_shared<core::AnalysisContext>(std::move(*context));
    } else {
        auto loaded = project::ProjectManager::load();
        LAPILLI_CHECK(loaded);
        manager = std::move(*loaded);
    }
    App app{single ? ContextSource{single} : ContextSource{manager}};
    if (single) install_trace(app, item.at("trace"), *single);
    const auto& requests = item.at("requests");
    for (std::size_t i = 0; i < requests.size(); ++i) {
        if (item.contains("after") && item.at("after") == i) box.put(item.at("edit"));
        check(answer(app, requests.at(i)), requests.at(i), box.tree,
              item.at("name").get<std::string>());
    }
}

LAPILLI_TEST("every recorded request gets the bytes of the Node server") {
    // Both recordings start from the same project.
    const auto base = golden("cli.json").at("base");
    std::size_t requests = 0;
    for (const auto& item : golden("web.json")) {
        replay(base, item);
        requests += item.at("requests").size();
    }
    LAPILLI_CHECK_EQ(requests, 190U);
}
} // namespace
} // namespace anatomia::web
