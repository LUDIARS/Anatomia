#include "core/analyze.hpp"
#include "project/paths.hpp"
#include "support.hpp"
#include "web_cache/domain_locator_comments.hpp"
#include "web_cache/domain_locator_store.hpp"

#include <map>
#include <optional>

namespace anatomia::tests::web_cache {
namespace {

core::AnalysisContext context(const Json& data, const std::string& repo) {
    core::AnalysisContext ctx;
    ctx.repo_path = repo;
    for (const auto& row : data.at("functions")) {
        FunctionNode fn;
        if (row.contains("id")) fn.id = AnchorId{str(row, "id")};
        fn.name = str(row, "name");
        const auto& range = row.at("sourceRange");
        fn.source_range.start.line = range.at("start").at("line").get<std::size_t>();
        fn.source_range.file_path = replaced(str(range, "filePath"), "<root>", repo);
        ctx.functions.push_back(std::move(fn));
    }
    return ctx;
}

web_cache::BusinessDomainView business(const Json& data) {
    web_cache::BusinessDomainView view;
    for (const auto& row : data.at("domains")) {
        web_cache::BusinessDomain domain;
        domain.id = str(row, "id");
        domain.name = str(row, "name");
        for (const auto& ref : row.at("specRefs"))
            domain.spec_refs.emplace_back().id = str(ref, "id");
        for (const auto& program : row.at("programDomains"))
            domain.program_domains.push_back(
                {str(program, "programDomainId"), 1, sources(program.at("codeSymbols"))});
        view.domains.push_back(std::move(domain));
    }
    return view;
}

web_cache::ProgramDomainView program(const Json& data) {
    web_cache::ProgramDomainView view;
    for (const auto& layer : data.at("layers")) {
        auto& target = view.layers.emplace_back();
        target.layer = str(layer, "layer");
        for (const auto& row : layer.at("domains")) {
            auto& domain = target.domains.emplace_back();
            domain.id = str(row, "id");
            domain.code_symbol_ids = strings(row, "codeSymbolIds");
            for (const auto& owner : row.at("businessDomains")) {
                auto& link = domain.business_domains.emplace_back();
                link.business_domain_id = str(owner, "businessDomainId");
                link.evidence.spec_clauses = sources(owner.at("evidence").at("specClauses"));
            }
        }
    }
    return view;
}

Json build_json(const std::vector<web_cache::LocatedDomain>& domains) {
    auto rows = Json::array();
    for (const auto& domain : domains) {
        auto functions = Json::array();
        for (const auto& row : domain.functions)
            functions.push_back({{"anchor", row.anchor},
                                 {"name", row.name},
                                 {"path", row.path},
                                 {"line", row.line},
                                 {"comment", row.comment ? Json(*row.comment) : Json(nullptr)},
                                 {"specRefs", row.spec_refs}});
        rows.push_back({{"id", domain.id},
                        {"layer", web_cache::to_string(domain.layer)},
                        {"name", domain.name},
                        {"functionCount", domain.functions.size()},
                        {"functions", std::move(functions)}});
    }
    return rows;
}

void write_files(const Scratch& scratch, const std::string& prefix, const Json& files) {
    for (const auto& [name, text] : files.items())
        lapilli::fs::write_file(lapilli::fs::from_utf8(scratch.file(prefix + name)),
                                text.get<std::string>());
}

Json ask(const std::string& cache, const Json& query) {
    const auto kind = query.at(0).get<std::string>();
    auto result = [&]() -> web_cache::LocatorResult<Json> {
        if (kind == "domains") return web_cache::list_prepared_domains(cache);
        const auto subject = query.at(1).get<std::string>();
        if (kind == "function") return web_cache::find_prepared_function(cache, subject);
        web_cache::FunctionQuery options;
        options.domain_id = subject;
        if (query.size() > 2) options.limit = query.at(2).get<double>();
        if (query.size() > 3) options.offset = query.at(3).get<double>();
        if (query.size() > 4) options.layer = query.at(4).get<std::string>();
        if (query.size() > 5) options.name = query.at(5).get<std::string>();
        return web_cache::list_prepared_functions(cache, options);
    }();
    if (result) return {{"result", *result}};
    return {{"error",
             {{"code", web_cache::to_string(result.error().code)},
              {"message", result.error().message}}}};
}

constexpr auto kIndex = "source comments and domain membership match Node";
LAPILLI_TEST(kIndex) {
    const auto data = golden("locator.json");
    const Scratch scratch;
    write_files(scratch, "repo/", data.at("sources"));
    const auto repo = scratch.file("repo");
    const auto ctx = context(data, repo);
    const auto read = web_cache::read_locator_comments(ctx);
    LAPILLI_CHECK_EQ(read.comments.size(), data.at("comments").size());
    for (const auto& row : data.at("comments"))
        LAPILLI_CHECK_EQ(read.comments.at(row.at(0).get<std::string>()),
                         row.at(1).get<std::string>());
    auto expected = data.at("unavailable").get<std::vector<std::string>>();
    constexpr std::string_view kRoot = "open '<root>/";
    for (auto& row : expected) {
        const auto token = row.find(kRoot);
        if (token == std::string::npos) continue;
        LAPILLI_CHECK(row.ends_with("'"));
        const auto child = token + kRoot.size();
        const auto path = project::path::join(repo, row.substr(child, row.size() - child - 1));
        row.replace(token, std::string::npos, "open '" + path + "'");
    }
    auto unavailable = read.unavailable;
    std::ranges::sort(unavailable);
    LAPILLI_CHECK_EQ(unavailable, expected);
    const auto owners = business(data.at("business"));
    const auto programs = program(data.at("program"));
    LAPILLI_CHECK_EQ(
        build_json(web_cache::build_domain_locator(ctx, owners, programs, read.comments)),
        data.at("build").at("domains"));
    const auto plain = web_cache::build_domain_locator(ctx, owners, programs);
    LAPILLI_CHECK_EQ(plain.size(), data.at("uncommented").size());
    for (std::size_t i = 0; i < plain.size(); ++i)
        LAPILLI_CHECK_EQ(plain.at(i).functions.size(), data.at("uncommented").at(i).size());
}

constexpr auto kFiles = "the published generation holds the bytes that Node writes";
LAPILLI_TEST(kFiles) {
    const auto data = golden("locator.json");
    const Scratch scratch;
    write_files(scratch, "repo/", data.at("sources"));
    const auto ctx = context(data, scratch.file("repo"));
    const auto domains = web_cache::build_domain_locator(
        ctx, business(data.at("business")), program(data.at("program")),
        web_cache::read_locator_comments(ctx).comments);
    const web_cache::LocatorStamp stamp{"demo", std::string(64, 'f'), "2026-01-02T03:04:05.000Z"};
    const auto cache = scratch.file("cache");
    for (int run = 0; run < 2; ++run) {
        static_cast<void>(take(web_cache::write_domain_locator(cache, stamp, domains)));
        const auto dir = scratch.file("cache/domain-locator/");
        const auto pointer = lapilli::json::parse(
            lapilli::fs::read_file_or_throw(lapilli::fs::from_utf8(dir + "current.json"), 1024));
        const auto generation = str(pointer, "generation");
        LAPILLI_CHECK_EQ(generation.size(), 36U);
        for (const auto& [name, text] : data.at("files").items()) {
            const auto expected = str(data, "generation");
            const auto bytes = lapilli::fs::read_file_or_throw(
                lapilli::fs::from_utf8(dir + replaced(name, expected, generation)), 1U << 20U);
            LAPILLI_CHECK_EQ(replaced(bytes, generation, expected), text.get<std::string>());
        }
    }
    // Both generations are recent, so a reader that still holds the first one keeps its files.
    std::size_t generations = 0;
    for (const auto& entry : std::filesystem::directory_iterator(
             lapilli::fs::from_utf8(scratch.file("cache/domain-locator"))))
        generations += entry.is_directory() ? 1U : 0U;
    LAPILLI_CHECK_EQ(generations, 2U);
    const std::vector twice{domains.at(0), domains.at(0)};
    const auto refused = web_cache::write_domain_locator(scratch.file("twice"), stamp, twice);
    LAPILLI_CHECK(!refused);
    LAPILLI_CHECK_EQ(refused.error().message, str(data, "duplicate"));
}

constexpr auto kQueries = "queries over the Node files answer and refuse like Node";
LAPILLI_TEST(kQueries) {
    const auto data = golden("locator.json");
    LAPILLI_CHECK(data.at("cases").size() > 100U);
    for (const auto& row : data.at("cases")) {
        const Scratch scratch;
        auto files = data.at("files");
        if (row.contains("file")) {
            if (row.at("text").is_null())
                files.erase(str(row, "file"));
            else
                files[str(row, "file")] = row.at("text");
        }
        write_files(scratch, "domain-locator/", files);
        const auto answer = ask(scratch.file(""), row.at("query"));
        const auto* key = row.contains("result") ? "result" : "error";
        LAPILLI_CHECK_EQ(lapilli::json::stringify(answer.value(key, Json(nullptr))),
                         lapilli::json::stringify(row.at(key)));
    }
}

constexpr auto kRetention = "generations older than an hour leave with the next publication";
LAPILLI_TEST(kRetention) {
    const Scratch scratch;
    const auto root = scratch.file("domain-locator/");
    const auto now = std::filesystem::file_time_type::clock::now();
    const std::map<std::string, int> ages{{"00000000-0000-4000-8000-000000000001", 5},
                                          {"00000000-0000-4000-8000-000000000002", 4},
                                          {"00000000-0000-4000-8000-000000000003", 3},
                                          {"00000000-0000-4000-8000-000000000004", 0},
                                          {"not-a-generation", 9}};
    for (const auto& [name, hours] : ages) {
        const auto path = lapilli::fs::from_utf8(root + name);
        std::filesystem::create_directories(path);
        std::filesystem::last_write_time(path, now - std::chrono::hours{hours});
    }
    static_cast<void>(take(web_cache::write_domain_locator(scratch.file(""), {}, {})));
    // The new generation and the newest predecessor are the two that always stay.
    const std::vector kept{std::pair{"1", false}, {"2", false}, {"3", false}, {"4", true}};
    for (const auto& [digit, stays] : kept)
        LAPILLI_CHECK_EQ(std::filesystem::exists(lapilli::fs::from_utf8(
                             root + "00000000-0000-4000-8000-00000000000" + digit)),
                         stays);
    LAPILLI_CHECK(std::filesystem::exists(lapilli::fs::from_utf8(root + "not-a-generation")));
}
} // namespace
} // namespace anatomia::tests::web_cache
