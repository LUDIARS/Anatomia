#include "../cache/reference.hpp"
#include "../fs/test_tree.hpp"
#include "contracts/checks.hpp"
#include "obs/utc.hpp"

#include <lapilli/text.hpp>

#include <stdexcept>

namespace anatomia::contracts {
namespace {
using fs::test::TestTree;
namespace stdfs = std::filesystem;
using namespace std::chrono;

stdfs::file_time_type file_time_for(sys_time<milliseconds> time) {
#ifdef _MSVC_STL_VERSION
    return time_point_cast<file_clock::duration>(clock_cast<file_clock>(time));
#else
    return time_point_cast<file_clock::duration>(file_clock::from_sys(time));
#endif
}

lapilli::Json as_node(const Verdict& verdict) {
    if (verdict) return *verdict;
    return true;
}

constexpr auto kContractPredicates = "all three contract predicates reproduce the Node verdicts";
LAPILLI_TEST(kContractPredicates) {
    const auto data = cache::test::reference().at("contracts");
    for (const auto& row : data.at("hosts")) {
        LAPILLI_CHECK_EQ(as_node(launch_host(true, row[0].get<std::string>())), row[1]);
    }
    LAPILLI_CHECK(!launch_host(false, "remote"));
    const std::vector<std::string> files = {"/r/a"};
    for (const auto& row : data.at("sources")) {
        LAPILLI_CHECK_EQ(as_node(source_target(false, row[0].get<std::string>(), "/r", files, "b")),
                         row[1]);
    }
    LAPILLI_CHECK(!source_target(true, "", "/r", files, "a"));
    LAPILLI_CHECK(source_target(true, "", "/r", files, "b"));
    std::vector<FileNode> headers(1);
    headers[0].functions.resize(1);
    const auto present = [](const AnchorId& id) { return id.value == "yes"; };
    for (const auto& row : data.at("headers")) {
        headers[0].path = row[0].get<std::string>();
        LAPILLI_CHECK_EQ(as_node(cpp_header_analysis(headers, present)), row[1]);
    }
    headers[0].path = "a.hpp";
    headers[0].functions[0].id = AnchorId{"no"};
    LAPILLI_CHECK(cpp_header_analysis(headers, present));
    headers[0].functions[0].id = AnchorId{"yes"};
    LAPILLI_CHECK(!cpp_header_analysis(headers, present));
}

constexpr auto kLogMetadata =
    "verdicts log metadata only, preserve result and propagate operation failure";
LAPILLI_TEST(kLogMetadata) {
    const TestTree tree;
    ContractLog log(lapilli::process::EnvList{{"VESTIGIUM_LOGS_DIR", tree.root()}});
    const ContractSpec spec{.contract_id = "contract", .id = "id", .where = "source"};
    const auto fn = [] { return std::string("unlogged result"); };
    LAPILLI_CHECK_EQ(contract(log, spec, fn), fn());
    const auto twice = contract(
        log, spec, fn, [](const auto&) { return launch_host(true, "remote"); },
        []() -> Verdict { return "pre failed"; });
    LAPILLI_CHECK_EQ(twice, fn());
    const auto fail = [](const auto&...) -> Verdict {
        throw std::runtime_error("unlogged exception");
    };
    LAPILLI_CHECK_EQ(contract(log, spec, fn, fail, fail), fn());
    LAPILLI_CHECK_THROWS_AS(contract(log, spec, [] { throw std::runtime_error("operation"); }),
                            std::runtime_error);
    const auto bytes =
        lapilli::fs::read_file_or_throw(tree.file("contracts.jsonl"), lapilli::unlimited);
    LAPILLI_CHECK(bytes.find("unlogged") == std::string::npos);
    const auto lines = lapilli::text::split(bytes, '\n');
    LAPILLI_CHECK_EQ(lines.size(), 6U);
    const auto record = lapilli::json::parse(lines[0]);
    LAPILLI_CHECK_EQ(record.at("msg"), "contract observed");
    LAPILLI_CHECK_EQ(record.at("ctx").at("phase"), "ok");
    LAPILLI_CHECK_EQ(record.at("ctx").at("observed_at").get<std::string>().size(), 24U);
    LAPILLI_CHECK_EQ(lapilli::json::parse(lines[1]).at("ctx").at("phase"), "pre");
    LAPILLI_CHECK_EQ(lapilli::json::parse(lines[2]).at("ctx").at("phase"), "post");
    LAPILLI_CHECK_EQ(lapilli::json::parse(lines[3]).at("msg"), "contract predicate threw");
    LAPILLI_CHECK_EQ(lapilli::json::parse(lines[4]).at("ctx").at("reason"), "post predicate threw");
    tree.write("file");
    ContractLog blocked(
        lapilli::process::EnvList{{"VESTIGIUM_LOGS_DIR", lapilli::fs::to_utf8(tree.file("file"))}});
    LAPILLI_CHECK_EQ(contract(blocked, spec, fn), fn());
}

constexpr auto kDailyRotation =
    "JST rotation appends to an existing day and prunes only expired contract archives";
LAPILLI_TEST(kDailyRotation) {
    const TestTree tree;
    const auto today = floor<days>(system_clock::now() + hours{9});
    const auto yesterday = today - days{1};
    const auto archive = "archive/contracts-" + obs::detail::utc_day(yesterday) + ".jsonl";
    tree.write("contracts.jsonl", "later\n");
    stdfs::last_write_time(tree.file("contracts.jsonl"), file_time_for(yesterday - hours{8}));
    tree.write(archive, "earlier\n");
    tree.write("archive/.contracts-2000-01-01.1.part");
    tree.write("archive/contracts-2000-01-01.backup");
    tree.write("archive/other-2000-01-01.jsonl");
    ContractLog log(lapilli::process::EnvList{{"VESTIGIUM_LOGS_DIR", tree.root()},
                                              {"AUGUR_CONTRACT_LOG_RETENTION_DAYS", "1"}});
    contract(log, {}, [] {});
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(tree.file(archive), lapilli::unlimited),
                     "earlier\nlater\n");
    LAPILLI_CHECK(!stdfs::exists(tree.file("archive/.contracts-2000-01-01.1.part")));
    LAPILLI_CHECK(stdfs::exists(tree.file("archive/contracts-2000-01-01.backup")));
    LAPILLI_CHECK(stdfs::exists(tree.file("archive/other-2000-01-01.jsonl")));
}

LAPILLI_TEST("contract archives use the JST day on both sides of midnight") {
    const auto today = floor<days>(system_clock::now() + hours{9});
    const auto day = today - days{2};
    const auto midnight = day - hours{9};
    for (const auto offset : {milliseconds{-1}, milliseconds{0}, milliseconds{1}}) {
        const TestTree tree;
        const auto observed = midnight + offset;
        const auto active = tree.file("contracts.jsonl");
        const auto name =
            "archive/contracts-" + obs::detail::utc_day(floor<days>(day + offset)) + ".jsonl";
        tree.write("contracts.jsonl", "previous\n");
        stdfs::last_write_time(active, file_time_for(observed));
        ContractLog log(lapilli::process::EnvList{{"VESTIGIUM_LOGS_DIR", tree.root()}});
        log.record({}, observed, "contract observed", "ok");
        LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(tree.file(name), lapilli::unlimited),
                         "previous\n");
        const auto entry =
            lapilli::json::parse(lapilli::fs::read_file_or_throw(active, lapilli::unlimited));
        const auto utc_date = obs::detail::utc_day(day - days{1});
        const auto clock = offset < milliseconds{0}    ? "T14:59:59.999Z"
                           : offset == milliseconds{0} ? "T15:00:00.000Z"
                                                       : "T15:00:00.001Z";
        LAPILLI_CHECK_EQ(entry.at("ctx").at("observed_at").get<std::string>(), utc_date + clock);
    }
}
} // namespace
} // namespace anatomia::contracts
