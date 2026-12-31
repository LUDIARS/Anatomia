// @spec C++ code-level static checks
#include "../fs/test_tree.hpp"
#include "code_checks/code_check_cli.hpp"
#include "code_checks/families.hpp"
#include "code_checks/format.hpp"
#include "code_checks/run.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>

#include <algorithm>
#include <array>
#include <set>

namespace anatomia::code_checks {
namespace {
using fs::test::TestTree;

CodeCheckReport inspect(std::string text, const CodeCheckConfig& config = default_config,
                        std::string file = "fixture.cpp") {
    const std::array inputs{SourceInput{std::move(file), std::move(text)}};
    auto report = run_code_checks(inputs, config);
    LAPILLI_CHECK(report);
    return std::move(*report);
}
std::size_t hits(const CodeCheckReport& report, const std::string& rule) {
    return static_cast<std::size_t>(std::ranges::count(report.findings, rule, &CodeFinding::rule));
}
constexpr auto kDeepSource = "a source nested too deeply is reported while the others are checked";
LAPILLI_TEST(kDeepSource) {
    const auto depth =
        lapilli::json::parse(lapilli::fs::read_file_or_throw("main-sync.json", 1U << 20))
            .at("depth");
    const std::array inputs{SourceInput{"deep.cpp", depth.at("deep").get<std::string>()},
                            SourceInput{"broken.cpp", "int f( {"},
                            SourceInput{"plain.cpp", "int* p = new int;\n"}};
    const auto report = run_code_checks(inputs, default_config).value();
    const auto& expected = depth.at("checks");
    LAPILLI_CHECK_EQ(report.files, expected.at("files").get<std::size_t>());
    LAPILLI_CHECK_EQ(lapilli::Json(report.parse_errors), expected.at("parseErrors"));
    auto rules = lapilli::Json::array();
    for (const auto& finding : report.findings)
        rules.push_back(lapilli::Json::array({finding.file, finding.rule}));
    LAPILLI_CHECK_EQ(rules, expected.at("rules"));
}
constexpr auto kRules =
    "exercise all 25 registered rules including measured and file-level findings";
LAPILLI_TEST(kRules) {
    CodeCheckConfig config;
    auto& limits = config.thresholds;
    limits.function_macros_per_file = 0;
    limits.declaration_distance = 1;
    limits.max_line_length = 36;
    limits.comment_required_complexity = 1;
    limits.cognitive_complexity = 1;
    limits.cyclomatic_complexity = 1;
    limits.function_length = 2;
    limits.parameter_count = 1;
    const auto report = inspect(R"sample(#define TOUCH(x) ((x) + 1)
struct Basket {
    void order();
};
// old();
// legacy();

int choice(int first, bool valid) {
    int q, unused;
    int price = 1;
    int quantity = 3;
    if (valid) {
        consume(price);
    }
    if (first) goto done;
    first = valid ? (first ? 1 : 2) : 0;
done:
    return first + quantity;
}
void demo(Item item) {
    auto ptr = new int(3);
    delete ptr;
    void* block = malloc(4); free(block);
    consume(reinterpret_cast<int*>(block));
    send(std::move(item));
    use(item);
}
int& example(int local) { return local; }
)sample",
                                config, "sample.HPP");
    LAPILLI_CHECK(report.parse_errors.empty());
    const auto rules = default_severities();
    LAPILLI_CHECK_EQ(rules.size(), 25U);
    for (const auto& entry : rules) LAPILLI_CHECK(hits(report, entry.first) > 0);
    for (const auto& item : report.findings) {
        LAPILLI_CHECK_EQ(item.file, "sample.HPP");
        LAPILLI_CHECK(item.line > 0 && item.column > 0);
        LAPILLI_CHECK(item.severity == *rules.get(item.rule));
    }
}
constexpr auto kScopes = "distinguish shadowed or renewed names and mutually exclusive paths";
LAPILLI_TEST(kScopes) {
    const auto report = inspect(R"cpp(
        void move_items(Item item, bool condition) {
            if (condition) {
                send(std::move(item));
            } else {
                show(item);
            }
            item.reset();
            {
                Item item;
                send(std::move(item));
            }
            {
                Item item;
                show(item);
            }
            for (auto& entry : entries) send(std::move(entry));
            for (auto& entry : entries) show(entry);
            if (condition) {
                send(std::move(item));
                return;
            }
            show(item);
            send(std::move(item));
            item = create();
            show(item);
        }
        void fallback(Item data) {
            bool used = false;
            while (ready()) {
                send(std::move(data));
                used = true;
            }
            if (!used) {
                consume(data);
            }
        }
        int& reference(int& value) { return value; }
        int* stable() {
            static int safe;
            return &safe;
        }
        void fill(void* storage) { new (storage) Item(); }
    )cpp");
    LAPILLI_CHECK(report.parse_errors.empty());
    LAPILLI_CHECK_EQ(report.totals.error, 0U);
    const auto live = inspect(R"cpp(
        void example(Item data) {
            bool done = false;
            while (next()) {
                send(std::move(data));
                done = true;
            }
            if (!done) {
                consume(data);
            }
            consume(data);
        }
        void range() {
            for (auto& item : items) {
                send(std::move(item));
                use(item);
            }
        }
        int recover(Item data) {
            try {
                return wrap(std::move(data));
            } catch (...) {
                return log(data);
            }
        }
    )cpp");
    LAPILLI_CHECK_EQ(hits(live, "memory/use-after-move"), 3U);
    LAPILLI_CHECK_EQ(live.totals.error, 3U);
}
constexpr auto kDeclarations = "limit scalar, const and relocation advice to eligible bindings";
LAPILLI_TEST(kDeclarations) {
    const auto report = inspect(R"cpp(
        void example() {
            std::lock_guard guard(mutex);
            int values[2];
            fill(values);
            if (int* ptr = lookup()) use(ptr);
            int item = 1;
            int counter = 0;
            while (next()) {
                use(item);
                ++counter;
            }
            int captured = 2;
            const auto read = [&]() { return captured; };
            read();
            int temp = 3;
            use(&temp);
            int scalar = 4;
            return_value(scalar);
        }
    )cpp");
    LAPILLI_CHECK(report.parse_errors.empty());
    LAPILLI_CHECK_EQ(hits(report, "declaration/const-candidate"), 0U);
    LAPILLI_CHECK_EQ(hits(report, "declaration/uninitialized"), 0U);
    LAPILLI_CHECK_EQ(hits(report, "declaration/unused"), 0U);
    LAPILLI_CHECK_EQ(hits(report, "placement/narrow-scope"), 0U);
}
constexpr auto kMeasures = "count nesting, recursion, logical runs, decisions and body lines";
LAPILLI_TEST(kMeasures) {
    CodeCheckConfig config;
    config.thresholds.cognitive_complexity = 0;
    config.thresholds.cyclomatic_complexity = 0;
    const auto report = inspect(R"cpp(
                                    int select(int value) {
                                        if (value && a && b || c) {
                                            while (a) {
                                                return select(1);
                                            }
                                        } else if (b)
                                            return 2;
                                        else
                                            return 3;
                                        switch (value) {
                                            case 1: step(); break;
                                            default: break;
                                        }
                                        return 0;
                                    }
                                )cpp",
                                config);
    LAPILLI_CHECK(report.parse_errors.empty());
    LAPILLI_CHECK_EQ(hits(report, "obfuscation/dense-line"), 0U);
    for (const auto& item : report.findings) {
        if (item.rule == "complexity/cognitive") LAPILLI_CHECK_EQ(item.value.value(), 9.0);
        if (item.rule == "complexity/cyclomatic") LAPILLI_CHECK_EQ(item.value.value(), 8.0);
    }
    LAPILLI_CHECK_EQ(hits(report, "complexity/cognitive"), 1U);
    LAPILLI_CHECK_EQ(hits(report, "complexity/cyclomatic"), 1U);
}
constexpr auto kDocs = "respect API visibility, documented examples and conventional members";
LAPILLI_TEST(kDocs) {
    const std::string text = R"cpp(// An order.
                                   class Order {
                                   public:
                                       Order() = default;
                                       Order(const Order&) = delete;
                                       ~Order();
                                       bool operator==(const Order&) const;
                                       // Recompute.
                                       void compute();

                                   private:
                                       void hidden();
                                   };
                                   // Usage:
                                   // compute();
                                   // compute();
                                   /// @code
                                   /// run();
    )cpp";
    const auto report = inspect(text, default_config, "order.hh");
    LAPILLI_CHECK(report.parse_errors.empty());
    LAPILLI_CHECK_EQ(hits(report, "comment/missing-doc"), 0U);
    LAPILLI_CHECK_EQ(hits(report, "comment/commented-out-code"), 0U);
    LAPILLI_CHECK_EQ(hits(inspect("void compute();"), "comment/missing-doc"), 0U);
}
constexpr auto kConfig = "validate references and retain default fields outside an override";
LAPILLI_TEST(kConfig) {
    const auto known = default_severities().keys();
    for (const auto* text :
         {R"({"extra":true})", R"({"severity":{"comment/missing-doc":"fatal"}})",
          R"({"severity":{"unknown":"error"}})", R"({"disabledRules":["nope"]})",
          R"({"thresholds":{"depth":1}})", R"({"thresholds":{"parameterCount":-1}})",
          R"({"thresholds":{"shortIdentifierAllow":[1]}})"}) {
        const auto result = parse_code_check_config(lapilli::json::parse(text), known);
        LAPILLI_CHECK(!result && result.error().code == CodeCheckError::InvalidConfig);
    }
    const auto config = parse_code_check_config(
        lapilli::json::parse(
            R"({"thresholds":{"cognitiveComplexity":25},)"
            R"("disabledRules":["memory/raw-delete"],"severity":{"memory/raw-new":"info"}})"),
        known);
    LAPILLI_CHECK(config);
    LAPILLI_CHECK_EQ(config->thresholds.cognitive_complexity, 25.0);
    LAPILLI_CHECK_EQ(config->thresholds.parameter_count, 6.0);
    const auto report = inspect("void run() { int* value = new int(2); delete value; }", *config);
    LAPILLI_CHECK_EQ(hits(report, "memory/raw-delete"), 0U);
    LAPILLI_CHECK_EQ(report.totals.error, 0U);
    LAPILLI_CHECK_EQ(report.totals.info, 1U);
}
constexpr auto kRecovery = "keep recovered findings, UTF-16 columns and stable file order";
LAPILLI_TEST(kRecovery) {
    const std::array inputs{SourceInput{"z.cpp", "void run(){ /*🦉*/ delete item; }"},
                            SourceInput{"a.cpp", "void run() { delete item }"}};
    const auto report = run_code_checks(inputs);
    LAPILLI_CHECK(report);
    LAPILLI_CHECK_EQ(report->parse_errors, std::vector<std::string>{"a.cpp"});
    LAPILLI_CHECK_EQ(report->findings.front().file, "a.cpp");
    LAPILLI_CHECK_EQ(report->findings.back().column, 20U);
    LAPILLI_CHECK_EQ(report->totals.error, 2U);
    LAPILLI_CHECK(format_code_check_report(*report).contains("syntax not fully parsed"));
}
constexpr auto kDiagnostics =
    "Node reports malformed settings at UTF-16 positions and rejects a BOM";
LAPILLI_TEST(kDiagnostics) {
    const TestTree repo;
    repo.write(kCodeCheckConfigPath, R"({"👁": 1,})");
    const auto broken = run_code_check_cli({}, repo.root());
    LAPILLI_CHECK(broken && broken->exit_code == 2);
    LAPILLI_CHECK_EQ(broken->output,
                     ".anatomia/code-checks.json: invalid JSON (Expected double-quoted property "
                     "name in JSON at position 9 (line 1 column 10))");
    repo.write(kCodeCheckConfigPath, "\xef\xbb\xbf{}");
    const auto bom = run_code_check_cli({}, repo.root());
    LAPILLI_CHECK(bom && bom->exit_code == 2);
    LAPILLI_CHECK(bom->output.contains("is not valid JSON"));
}
constexpr auto kInputs = "honor files, directories, config errors and severity thresholds";
LAPILLI_TEST(kInputs) {
    const TestTree repo;
    repo.write("src/alpha.cc", "void run() { delete ptr; }");
    for (const auto* file : {"src/legacy.c", "src/.git/skip.cc", "src/node_modules/library.cpp"})
        repo.write(file, "void run() { delete ptr; }");
    const std::array<std::string_view, 4> args{"src", "src/alpha.cc", "--fail-on", "none"};
    const auto report = run_code_check_cli(args, repo.root());
    LAPILLI_CHECK(report && report->exit_code == 0);
    LAPILLI_CHECK(report->output.ends_with("1 file(s): 1 error(s), 0 warning(s), 0 info"));
    const std::array<std::string_view, 1> missing{"absent.hpp"};
    LAPILLI_CHECK(!run_code_check_cli(missing, repo.root()));
    repo.write(kCodeCheckConfigPath, R"({"thresholds":{"unknown":1}})");
    const auto error = run_code_check_cli(args, repo.root());
    LAPILLI_CHECK(error && error->exit_code == 2);
    LAPILLI_CHECK_EQ(error->output, ".anatomia/code-checks.json: unknown threshold 'unknown'");
}
} // namespace
} // namespace anatomia::code_checks
