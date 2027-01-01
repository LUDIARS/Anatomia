// Replays the calls that scripts/native/dump/08-entry.mjs made to Node.
#include "core/analyze.hpp"
#include "fs/test_tree.hpp"
#include "project/cache.hpp"
#include "project/manager.hpp"
#include "providers/support.hpp"
#include "reply_server.hpp"
#include "web/routes/app.hpp"
#include "web/server.hpp"

#include <lapilli/process.hpp>

#include <chrono>
#include <filesystem>
#include <iostream>
#include <memory>
#include <thread>

namespace {
using namespace anatomia;
using fs::test::TestTree;
namespace disk = lapilli::fs;

Json golden(std::string_view name) {
    const auto tests = disk::from_utf8(__FILE__).parent_path().parent_path();
    return lapilli::json::parse(
        disk::read_file_or_throw(tests / "golden/08" / disk::from_utf8(name), 1U << 20));
}

void replace(std::string& text, std::string_view from, std::string_view to) {
    std::size_t offset = 0;
    while ((offset = text.find(from, offset)) != std::string::npos) {
        text.replace(offset, from.size(), to);
        offset += to.size();
    }
}

// Whether the text at an offset has this shape: "d" stands for a digit.
bool shaped(std::string_view text, std::size_t offset, std::string_view shape) {
    if (text.size() - offset < shape.size()) return false;
    for (std::size_t i = 0; i < shape.size(); ++i) {
        const char have = text[offset + i];
        if (shape[i] == 'd' ? have < '0' || have > '9' : have != shape[i]) return false;
    }
    return true;
}

// The same masks as in the generator: the tree, timestamps and the clock part of a job id.
std::string mask(std::string text, const TestTree& tree) {
    replace(text, tree.root(), "<tmp>");
    constexpr std::string_view kTime = "20dd-dd-ddTdd:dd:dd.dddZ";
    constexpr std::string_view kJob = "analysis-d-ddddddddddddd";
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (shaped(text, i, kTime)) text.replace(i, kTime.size(), "<time>");
        if (shaped(text, i, kJob)) text.replace(i + 11, 13, "<ms>");
    }
    return text;
}

void plant(const TestTree& tree, const Json& files, std::string_view folder) {
    for (const auto& [name, text] : files.items()) {
        LAPILLI_CHECK(!disk::from_utf8(name).is_absolute() && !name.contains(".."));
        tree.write(std::string{folder} + name, text.get<std::string>());
    }
}

void prepare(const TestTree& tree, const Json& reference, const Json& sample) {
    std::filesystem::create_directory(tree.file("home"));
    plant(tree, reference.at("files"), "shop/");
    if (sample.contains("files")) plant(tree, sample.at("files"), "shop/");
    if (!sample.contains("projects")) return;
    const auto& projects = sample.at("projects");
    auto text = lapilli::json::stringify(
        Json{{"version", 1},
             {"selected", projects.empty() ? Json(nullptr) : projects.at(0).at("id")},
             {"projects", projects}});
    replace(text, "<tmp>", tree.root());
    tree.write("home/projects.json", text);
}

// Show a long mismatch from the first byte that differs.
std::string difference(std::string_view have, std::string_view want) {
    std::size_t at = 0;
    while (at < have.size() && at < want.size() && have[at] == want[at]) ++at;
    const auto from = at < 80 ? 0 : at - 80;
    return "  native " + std::string{have.substr(from, 240)} + "\n  node   " +
           std::string{want.substr(from, 240)} + "\n";
}

// The service of a case, its variables and the requests that it must receive.
class Service {
public:
    Service(const TestTree& tree, const Json& sample)
        : server_(sample.value("replies", Json::array())), variables_(Json::object()) {
        // No case may reach a model that this machine is signed in to.
        auto env = Json{{"ANATOMIA_LLM_BACKEND", "stub"}};
        env.update(sample.value("env", Json::object()));
        for (const auto& [name, value] : env.items()) {
            auto text = value.get<std::string>();
            replace(text, "<tmp>", tree.root());
            replace(text, "<server>", server_.base());
            variables_[name] = text;
        }
    }
    [[nodiscard]] const Json& variables() const { return variables_; }
    // Background requests arrive after the answer that started them.
    void await(std::size_t count) const {
        for (int i = 0; i < 1200 && server_.sent().size() < count; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    [[nodiscard]] std::string check(const TestTree& tree, const Json& sample) const {
        const auto sent = mask(lapilli::json::stringify(server_.sent()), tree);
        const auto want = lapilli::json::stringify(sample.value("sent", Json::array()));
        if (sent == want) return {};
        return sample.at("name").get<std::string>() + " sends\n" + difference(sent, want);
    }

private:
    project::test::ReplyServer server_;
    Json variables_;
};

constexpr auto kCommands = "knowledge, scenes, domains and project analyze print what Node prints";
LAPILLI_TEST(kCommands) {
    const auto reference = golden("entry-cli.json");
    const auto exe = disk::to_utf8(std::filesystem::current_path() / "anatomia");
    std::string mismatches;
    for (const auto& sample : reference.at("cases")) {
        const TestTree tree;
        prepare(tree, reference, sample);
        const Service service{tree, sample};
        for (const auto& command : sample.at("commands")) {
            lapilli::process::Spec process;
            process.cwd = tree.file(sample.contains("projects") ? "." : "shop");
            process.env = {{"HOME", tree.root()},
                           {"TMPDIR", tree.root()},
                           {"ANATOMIA_HOME", disk::to_utf8(tree.file("home"))},
                           {"ANATOMIA_VESTIGIUM", "0"},
                           {"GIT_CEILING_DIRECTORIES", tree.root()},
                           {"GIT_CONFIG_NOSYSTEM", "1"}};
            for (const auto& [name, value] : service.variables().items())
                process.env.emplace_back(name, value.get<std::string>());
            process.argv = command.at("args").get<std::vector<std::string>>();
            process.argv.insert(process.argv.begin(), exe);
            const auto result = lapilli::process::run(process);
            const auto name = sample.at("name").get<std::string>() + " " +
                              lapilli::json::stringify(command.at("args"));
            if (result.exit_code != command.at("code").get<int>())
                mismatches += name + " exits with " + std::to_string(result.exit_code) + "\n";
            for (const auto& [stream, text] : {std::pair{"stdout", mask(result.out, tree)},
                                               std::pair{"stderr", mask(result.err, tree)}}) {
                const auto want = command.at(stream).get<std::string>();
                if (text != want) mismatches += name + " " + stream + "\n" + difference(text, want);
            }
        }
        mismatches += service.check(tree, sample);
    }
    std::cerr << mismatches;
    LAPILLI_CHECK(mismatches.empty());
}

using Handler = lapilli::http::SyncHandler;
lapilli::http::ServerResponse send(const Handler& handler, const TestTree& tree, const Json& call) {
    lapilli::http::ServerRequest request;
    request.method = call.at("method").get<std::string>();
    request.target = request.path = call.at("path").get<std::string>();
    request.remote_address = "127.0.0.1";
    request.headers = {{"Host", "localhost"}, {"Authorization", "Bearer fixture"}};
    request.body = call.value("body", "");
    replace(request.body, "<tmp>", tree.root());
    return handler(request);
}

// Poll like the panel until the queue is idle.
lapilli::http::ServerResponse settled(const Handler& handler, const TestTree& tree,
                                      const Json& call) {
    for (int i = 0; i < 2400; ++i) {
        auto response = send(handler, tree, call);
        if (lapilli::json::parse(response.body).at("active") == false) return response;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    throw std::runtime_error("the queue did not finish");
}

std::string replay(const Handler& handler, const TestTree& tree, const Json& sample,
                   const Service& service) {
    std::string mismatches;
    for (const auto& call : sample.at("calls")) {
        const auto response =
            call.contains("settle") ? settled(handler, tree, call) : send(handler, tree, call);
        if (call.contains("sent")) service.await(call.at("sent").get<std::size_t>());
        const auto text = mask(response.body, tree);
        const auto want = call.at("text").get<std::string>();
        if (response.status == call.at("status").get<int>() && text == want) continue;
        mismatches +=
            sample.at("name").get<std::string>() + " " + call.at("method").get<std::string>() +
            " " + call.at("path").get<std::string>() + " " + call.value("body", "").substr(0, 160) +
            " answers " + std::to_string(response.status) + "\n" + difference(text, want);
    }
    return mismatches;
}

// Registered roots are relative, because fingerprints hash the paths of the sources.
class Inside {
public:
    explicit Inside(const TestTree& tree) : before_(std::filesystem::current_path()) {
        std::filesystem::current_path(tree.file("."));
    }
    Inside(const Inside&) = delete;
    Inside& operator=(const Inside&) = delete;
    Inside(Inside&&) = delete;
    Inside& operator=(Inside&&) = delete;
    ~Inside() {
        std::error_code error;
        std::filesystem::current_path(before_, error);
    }

private:
    std::filesystem::path before_;
};

void prepare_view(project::ProjectManager& manager, const Json& view) {
    const auto dir = disk::from_utf8(manager.cache().dir_for("shop").value()) / "web";
    std::filesystem::create_directories(dir);
    disk::write_file(dir / "program-domain-view.json", view.get<std::string>());
}

// The knowledge log keeps each issued task once.
std::string check_log(const TestTree& tree, const Json& sample) {
    if (!sample.contains("log")) return {};
    const auto path = tree.file("shop/spec/data/domain-map/shop.knowledge.jsonl");
    const auto text = mask(disk::read_file_or_throw(path, 1U << 20), tree);
    const auto want = sample.at("log").get<std::string>();
    if (text == want) return {};
    return sample.at("name").get<std::string>() + " log\n" + difference(text, want);
}

constexpr auto kRequests =
    "project, gate, migration, scene and adjust routes answer like Node with and without a "
    "registry";
LAPILLI_TEST(kRequests) {
    const auto reference = golden("entry-web.json");
    std::string mismatches;
    for (const auto& sample : reference.at("cases")) {
        const TestTree tree;
        prepare(tree, reference, sample);
        const Inside inside{tree};
        const Service service{tree, sample};
        const providers::test::Environment environment{service.variables()};
        if (sample.contains("projects")) {
            auto manager = project::ProjectManager::load({disk::to_utf8(tree.file("home")), {}});
            LAPILLI_CHECK(manager);
            if (sample.contains("view")) prepare_view(*manager, sample.at("view"));
            web::App app{web::ContextSource{*manager}};
            mismatches += replay(web::create_app("fixture", {}, {}, &app), tree, sample, service);
        } else {
            auto context = core::analyze("shop");
            LAPILLI_CHECK(context);
            web::App app{web::ContextSource{
                std::make_shared<const core::AnalysisContext>(std::move(*context))}};
            mismatches += replay(web::create_app("fixture", {}, {}, &app), tree, sample, service);
        }
        mismatches += service.check(tree, sample) + check_log(tree, sample);
    }
    std::cerr << mismatches;
    LAPILLI_CHECK(mismatches.empty());
}
} // namespace
