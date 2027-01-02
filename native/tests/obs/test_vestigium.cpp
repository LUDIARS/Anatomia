#include "obs/request_usage.hpp"
#include "obs/request_usage_report.hpp"
#include "obs/vestigium.hpp"
#include "support.hpp"

#include <lapilli/lines.hpp>
#include <lapilli/test/check.hpp>

#include <algorithm>
#include <stdexcept>
#include <thread>

namespace obs = anatomia::obs;
namespace fs = std::filesystem;

namespace {
void configure(const fs::path& root) {
    obs::vg_shutdown();
    obs::test::set_env("NODE_ENV", "production");
    obs::test::set_env("VITEST", "false");
    obs::test::set_env("ANATOMIA_VESTIGIUM", "1");
    obs::test::set_env("VESTIGIUM_LOGS_DIR", lapilli::fs::to_utf8(root));
    obs::test::set_env("VESTIGIUM_RETENTION_DAYS", "14");
}
} // namespace

constexpr auto kSafeFailure =
    "optional logger failures are one sanitized line and paths use component boundaries";
LAPILLI_TEST(kSafeFailure) {
    const auto golden = obs::test::reference();
    for (const auto& item : golden.at("notices")) {
        LAPILLI_CHECK_EQ(obs::vestigium_disabled_notice(item.at(0).get<std::string>()),
                         item.at(1).get<std::string>());
    }
    for (const auto& item : golden.at("paths")) {
        LAPILLI_CHECK_EQ(obs::is_vg_log_write_failure(item.at(0), "C:/work/logs/"),
                         item.at(1).get<bool>());
        LAPILLI_CHECK(!obs::is_vg_log_write_failure(item.at(0), ""));
    }
    for (const auto* code : {"EPERM", "EACCES", "EBUSY", "EMFILE", "ENFILE", "ENOSPC", "EROFS"}) {
        LAPILLI_CHECK(obs::is_vg_log_write_failure({{"code", code}, {"path", "/logs"}}, "/logs"));
    }
}

constexpr auto kDisabledLogger =
    "before init, when disabled, and on initialization failure logging remains optional";
LAPILLI_TEST(kDisabledLogger) {
    const obs::test::Scratch scratch;
    configure(scratch.root);
    obs::vg_write("info", "ignored");
    for (const auto* key : {"ANATOMIA_VESTIGIUM", "VITEST", "NODE_ENV"}) {
        configure(scratch.root);
        obs::test::set_env(key, key == std::string_view{"VITEST"}
                                    ? "true"
                                    : (key == std::string_view{"NODE_ENV"} ? "test" : "0"));
        obs::init_vestigium();
        LAPILLI_CHECK(!obs::vg_enabled());
    }
    LAPILLI_CHECK(!fs::exists(scratch.root / "anatomia"));
    const auto obstacle = scratch.root / "file";
    lapilli::fs::write_file(obstacle, "keep");
    configure(obstacle);
    obs::init_vestigium();
    LAPILLI_CHECK(!obs::vg_enabled());
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(obstacle, 16), "keep");
}

constexpr auto kObserver =
    "Vestigium writer, completion observer, spans and usage reader interoperate";
LAPILLI_TEST(kObserver) {
    const obs::test::Scratch scratch;
    configure(scratch.root);
    const auto root = scratch.root / "anatomia";
    lapilli::fs::write_file(root / "2001-01-01.jsonl", "expired");
    lapilli::fs::write_file(root / "2001-01-02.jsonl.gz", "expired");
    lapilli::fs::write_file(root / "keep.txt", "keep");
    obs::init_vestigium({.capture_console = false});
    obs::init_vestigium();
    LAPILLI_CHECK(obs::vg_enabled());
    LAPILLI_CHECK(!fs::exists(root / "2001-01-01.jsonl"));
    LAPILLI_CHECK(!fs::exists(root / "2001-01-02.jsonl.gz"));
    LAPILLI_CHECK(fs::exists(root / "keep.txt"));
    obs::test::set_env("ANATOMIA_CALLER", "Caller_X");
    const int result = obs::observe_request("cli", "plan", [] { return 7; });
    LAPILLI_CHECK_EQ(result, 7);
    LAPILLI_CHECK_EQ(obs::with_vg_span("scan", {{"count", 5}}, [] { return 6; }), 6);
    LAPILLI_CHECK_THROWS_AS(
        obs::with_vg_span("failure", nullptr, [] { throw std::runtime_error("read failed"); }),
        std::runtime_error);
    obs::vg_write("info", std::string(65537, 'x'));
    obs::vg_shutdown();
    obs::vg_shutdown();
    obs::vg_write("info", "ignored");
    LAPILLI_CHECK(!obs::vg_enabled());

    std::vector<std::string> days;
    std::vector<lapilli::Json> rows;
    for (const auto& name : lapilli::fs::list_files_recursive(root)) {
        if (!name.ends_with(".jsonl")) continue;
        days.push_back(name.substr(0, 10));
        const auto raw = lapilli::fs::read_file_or_throw(root / name, 1U << 20);
        for (const auto& line : lapilli::lines::split_lines(raw)) {
            rows.push_back(lapilli::json::parse(line.text));
        }
    }
    LAPILLI_CHECK_EQ(rows.size(), 6U);
    const auto& event = rows.at(0);
    LAPILLI_CHECK_EQ(event.at("msg"), lapilli::Json(obs::kRequestEvent));
    LAPILLI_CHECK_EQ(event.at("service"), "anatomia");
    LAPILLI_CHECK_EQ(event.at("channel"), "app");
    LAPILLI_CHECK_EQ(event.at("level"), "info");
    LAPILLI_CHECK(event.at("ts").is_number_integer());
    LAPILLI_CHECK(event.at("pid").get<int>() > 0);
    LAPILLI_CHECK_EQ(event.at("ctx").at("caller"), "caller_x");
    LAPILLI_CHECK_EQ(rows.at(1).at("msg"), "scan start");
    LAPILLI_CHECK_EQ(rows.at(2).at("msg"), "scan done");
    LAPILLI_CHECK_EQ(rows.at(2).at("ctx").at("count"), 5);
    LAPILLI_CHECK(rows.at(2).at("ctx").contains("duration_ms"));
    LAPILLI_CHECK(!rows.at(3).contains("ctx"));
    LAPILLI_CHECK_EQ(rows.at(4).at("level"), "fatal");
    LAPILLI_CHECK_EQ(rows.at(4).at("ctx").at("kind"), "failure");
    LAPILLI_CHECK_EQ(rows.at(4).at("ctx").at("message"), "read failed");
    LAPILLI_CHECK(rows.at(5).at("msg").get<std::string>().ends_with("…(truncated 33)"));
    const auto report = obs::read_usage_report(days);
    LAPILLI_CHECK(report);
    LAPILLI_CHECK_EQ(report->at("total"), 1);
    LAPILLI_CHECK_EQ(report->at("malformedLines"), 0);
}

constexpr auto kParallelCompletion = "parallel completion notifications write whole lines";
LAPILLI_TEST(kParallelCompletion) {
    const obs::test::Scratch scratch;
    configure(scratch.root);
    obs::init_vestigium();
    const auto worker = [] {
        for (int i = 0; i < 25; ++i) obs::observe_request("cli", "find", [] {});
    };
    std::jthread first(worker);
    std::jthread second(worker);
    first.join();
    second.join();
    obs::vg_shutdown();
    std::vector<std::string> days;
    for (const auto& name : lapilli::fs::list_files_recursive(scratch.root / "anatomia")) {
        days.push_back(name.substr(0, 10));
    }
    const auto report = obs::read_usage_report(days);
    LAPILLI_CHECK(report && report->at("total") == 50 && report->at("malformedLines") == 0);
}
