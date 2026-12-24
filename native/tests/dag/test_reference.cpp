// Domain: static-anatomy
#include "dag_cases.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/json.hpp>

#include <algorithm>
#include <iostream>
#include <map>
#include <sstream>
#include <vector>

namespace anatomia::dag {
namespace {
using lapilli::json::stringify;
using std::to_string;
using Files = std::map<std::string, FileNode>;

std::vector<std::string> lines(const std::string& suite) {
    std::istringstream input{cases::read(suite + ".data")};
    std::vector<std::string> result;
    for (std::string line; std::getline(input, line);) result.push_back(line);
    return result;
}

struct Row {
    std::string policy;
    std::string path;
    std::string source;
};

Row fields(const std::string& row) {
    const auto first = row.find('|');
    LAPILLI_CHECK(first != std::string::npos);
    const auto second = row.find('|', first + 1);
    LAPILLI_CHECK(second != std::string::npos);
    return {row.substr(0, first), row.substr(first + 1, second - first - 1),
            row.substr(second + 1)};
}

// imports.mjs quotes literal double quotes before interpreting JSON escapes.
// methods.mjs and typescript.mjs only expand CR and LF.
std::string decode(const std::string& raw, bool json) {
    if (!json) {
        return lapilli::text::js_join(
            lapilli::text::js_split(
                lapilli::text::js_join(lapilli::text::js_split(raw, "\\r"), "\r"), "\\n"),
            "\n");
    }
    std::string encoded = "\"";
    for (char c : raw) {
        if (c == '"') encoded += '\\';
        encoded += c;
    }
    return lapilli::json::parse(encoded + "\"").get<std::string>();
}

std::string report(const Files& files) {
    std::string result;
    std::vector<FileNode> snapshot;
    for (const auto& [path, file] : files) {
        result += "file " + stringify(path) + " " + file.hash.value() + "\n";
        for (const auto& fn : file.functions) {
            result += "anchor " + to_string(fn.source_range.start.line) + " " + stringify(fn.name) +
                      " " + fn.id.value().value + "\n";
        }
        snapshot.push_back(file);
    }
    auto repo = build_repo_node(std::move(snapshot));
    LAPILLI_CHECK(repo.has_value());
    return result + "repo " + repo->hash + "\n";
}

std::string shapes(const FileNode& file, bool hex) {
    std::string result;
    for (const auto& fn : file.functions) {
        const auto& start = fn.source_range.start;
        result += file.path + "\t" + to_string(start.line) + "\t" + fn.name + "\t" +
                  to_string(start.column) + "\t" +
                  (hex ? lapilli::crypto::to_hex(fn.signature) : fn.signature) + "\t" +
                  fn.signature_shape.value() + "\t" + normalize(*fn.body_ast) + "\t" +
                  fn.structural_hash.value() + "\t" + fn.id.value().value + "\n";
    }
    return result;
}

Json legacy_row(const FileNode& file, bool error) {
    auto ids = Json::array();
    for (const auto& fn : file.functions) ids.push_back(fn.id.value().value);
    return Json::array({file.path, error, ids});
}

// Query routing belongs to graph/search. Check each Node hit against its
// extracted raw signature, location and anchor, including overloaded methods.
void check_hits(const Json& finds, const Files& files) {
    for (const auto& hits : finds) {
        for (const auto& hit : hits) {
            const auto& file = files.at(hit.at(0).get<std::string>());
            LAPILLI_CHECK(std::ranges::any_of(file.functions, [&](const FunctionNode& fn) {
                return hit == Json::array({file.path, fn.source_range.start.line, fn.name,
                                           fn.signature, fn.id.value().value});
            }));
        }
    }
}

// Compare the extracted declarations independently of directory traversal order.
void check_bases(const std::string& golden, const Files& files) {
    const auto begin = golden.find("[bases]\n");
    const auto end = golden.find("[queries]\n");
    LAPILLI_CHECK(begin < end && end != std::string::npos);
    std::vector<std::string> actual;
    std::vector<std::string> expected;
    for (const auto& [path, file] : files) {
        if (!file.types) continue;
        for (const auto& type : *file.types) {
            auto row = stringify(path) + " " + type.name;
            for (const auto& base : type.bases) row += " " + base;
            actual.push_back(row);
        }
    }
    std::istringstream input{golden.substr(begin + 8, end - begin - 8)};
    for (std::string line; std::getline(input, line);) expected.push_back(line);
    std::ranges::sort(actual);
    std::ranges::sort(expected);
    LAPILLI_CHECK(actual == expected);
}

void check_heritage(const std::string& golden, const Files& files) {
    check_bases(golden, files);
    const auto end = golden.find("[queries]\n");
    const auto accepted = golden.find("[accepted]\n");
    LAPILLI_CHECK(accepted != std::string::npos);
    std::istringstream queries{golden.substr(end + 10, accepted - end - 10)};
    for (std::string line; std::getline(queries, line);) {
        std::istringstream row{line};
        std::string owner;
        std::string method;
        LAPILLI_CHECK(row >> owner >> method);
        for (std::string id; row >> id;) {
            LAPILLI_CHECK(std::ranges::any_of(files, [&](const auto& entry) {
                return std::ranges::any_of(entry.second.functions, [&](const FunctionNode& fn) {
                    return fn.id->value == id && fn.name == method;
                });
            }));
        }
    }
    std::string output = "[accepted]\n";
    for (const std::string suite : {"methods", "nested"}) {
        for (const auto& row : lines(suite)) {
            const auto [policy, path, source] = fields(row);
            if (policy != "heritage") continue;
            const auto file = cases::analyze(path, decode(source, false));
            output += suite + " " + path;
            for (const auto& fn : file.functions) output += " " + fn.id->value;
            output += "\n";
        }
    }
    cases::equal("accepted", output, golden.substr(accepted));
}

void check_sections(const std::string& suite, const std::string& output, bool grouped,
                    const Json& legacy, const Files& files) {
    const auto golden = cases::read(suite + ".golden");
    const auto start = golden.rfind("[legacy]\n");
    LAPILLI_CHECK(start != std::string::npos);
    cases::equal(suite, output, golden.substr(0, start));
    const auto end = golden.find("[bases]\n");
    const auto part = lapilli::json::parse(golden.substr(start + 9, end - start - 9));
    cases::equal(suite + " legacy", stringify(legacy),
                 stringify(grouped ? part.at("rejected") : part));
    if (grouped) check_hits(part.at("finds"), files);
    if (suite == "heritage") check_heritage(golden, files);
}

// Only methods suites share a repo. All other variants use fresh, single-file roots.
void check_suite(const std::string& suite, std::vector<std::string> rows) {
    const bool grouped =
        suite == "methods" || suite == "tsx" || suite == "nested" || suite == "heritage";
    Files files;
    auto legacy = Json::array();
    std::string output;
    for (const auto& row : rows) {
        const auto [key, path, raw] = fields(row);
        bool error = false;
        auto file = cases::analyze(path, decode(raw, !grouped), path, &error);
        if (grouped ? key != "ok" : (key == "reject" || key == "aliases" || key == "objects")) {
            legacy.push_back(legacy_row(file, error));
            continue;
        }
        LAPILLI_CHECK(!error);
        if (grouped) {
            output += shapes(file, false);
            LAPILLI_CHECK(files.emplace(path, std::move(file)).second);
        } else {
            output += "[" + key + "]\n" + shapes(file, suite != "imports" && suite != "attributes");
            output += report({{path, file}});
        }
    }
    if (grouped) output = "[report]\n" + report(files) + "[shapes]\n" + output;
    check_sections(suite, output, grouped, legacy, files);
}

// Re-run promoted methods as accepted nested inputs, in addition to their original legacy rows.
void append_moved(std::vector<std::string>& inputs) {
    for (const auto& row : lines("methods")) {
        if (row.starts_with("moved|")) inputs.push_back("ok" + row.substr(5));
    }
}

constexpr auto kVariants = "script signatures, normalized bodies, anchors and recovered trees";
LAPILLI_TEST(kVariants) {
    std::size_t rows = 0;
    std::size_t suites = 0;
    for (const auto& entry : std::filesystem::directory_iterator(".")) {
        if (entry.path().extension() != ".data") continue;
        const auto suite = entry.path().stem().string();
        if (suite == "repo" || suite == "typescript") continue;
        auto inputs = lines(suite);
        rows += inputs.size();
        if (suite == "nested") append_moved(inputs);
        check_suite(suite, std::move(inputs));
        ++suites;
    }
    LAPILLI_CHECK(suites >= 26 && rows >= 1087);
    std::cout << suites << " script suites, " << rows << " rows\n";
}

bool excluded(std::string_view path) {
    return path.ends_with(".d.ts") || path.starts_with("dist/") ||
           path.starts_with("node_modules/");
}

constexpr auto kTypescript = "typescript.data worktree edits and rejected syntax";
LAPILLI_TEST(kTypescript) {
    const auto rows = lines("typescript");
    LAPILLI_CHECK(rows.size() >= 25);
    std::string rejected;
    Files files;
    std::string output;
    std::string last;
    for (const auto& row : rows) {
        const auto [key, path, source] = fields(row);
        bool error = false;
        auto file = cases::analyze(path, decode(source, false), path, &error);
        if (key == "reject") {
            rejected += stringify(legacy_row(file, error)) + "\n";
            continue;
        }
        if (excluded(path)) {
            LAPILLI_CHECK(file.functions.empty());
            continue;
        }
        if (!last.empty() && key != last) output += "[" + last + "]\n" + report(files);
        files.insert_or_assign(path, std::move(file));
        last = key;
    }
    output += "[" + last + "]\n" + report(files) + "[reject]\n" + rejected;
    cases::equal("typescript", output, cases::read("typescript.golden"));
}

constexpr auto kRepo = "C++ path scopes, file hashes, subset and changed repositories";
LAPILLI_TEST(kRepo) {
    Files files;
    const auto rows = lines("repo");
    LAPILLI_CHECK(rows.size() >= 15);
    for (const auto& row : rows) {
        const auto split = row.find('|');
        const auto path = row.substr(0, split);
        const auto source = row.substr(split + 1);
        auto file = cases::analyze(path, source + "\n");
        if (source == "@")
            LAPILLI_CHECK(file.functions.empty());
        else
            files.emplace(path, std::move(file));
    }
    cases::equal("repo", report(files), cases::read("repo.golden"));
    Files subset;
    for (const std::string path : {"a/same.cpp", "z/same.CPP"})
        subset.emplace(path, files.at(path));
    cases::equal("subset", report(subset), cases::read("subset.golden"));
    files.at("d.c") = cases::analyze("d.c", "int same(){return 8;}\n");
    cases::equal("changed", report(files), cases::read("changed.golden"));

    // Source contents and relative paths from scripts/native/ref-git.mjs.
    Files tracked;
    int value = 0;
    for (const std::string path : {"tracked.cpp", "src/keep.cpp", "with space.hpp", "fresh.cpp",
                                   "src/allow.h", "module/module.cpp"}) {
        tracked.emplace(path,
                        cases::analyze(path, "int same(){return " + to_string(++value) + ";}\n"));
    }
    cases::equal("git", report(tracked), cases::read("git.golden"));
}
} // namespace
} // namespace anatomia::dag
