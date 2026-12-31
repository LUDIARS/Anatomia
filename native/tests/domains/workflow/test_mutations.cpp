#include "../../knowledge/cases.hpp"
#include "domains/workflow/file_rollback.hpp"
#include "domains/workflow/keyed_mutex.hpp"
#include "domains/workflow/support.hpp"

#include <atomic>
#include <thread>

namespace anatomia::domains {
namespace {
constexpr auto kRestore =
    "restore binary contents once per path and retain an error from an unrestorable target";
LAPILLI_TEST(kRestore) {
    knowledge::cases::Directory dir;
    const auto file = dir.scratch_path() / "known";
    const auto fresh = dir.scratch_path() / "fresh";
    const std::string bytes{"\0x", 2};
    lapilli::fs::write_file(file, bytes);
    const workflow::Names paths{lapilli::fs::to_utf8(file), lapilli::fs::to_utf8(fresh),
                                lapilli::fs::to_utf8(file)};
    const auto status = with_file_rollback<int>(paths, [&]() -> WorkflowResult<int> {
        lapilli::fs::write_file(file, "replaced");
        std::filesystem::create_directory(fresh);
        return workflow::failure("operation failed");
    });
    LAPILLI_CHECK(!status);
    const auto& error = std::get<FileRollbackError>(status.error());
    LAPILLI_CHECK_EQ(error.restore_errors.size(), 1U);
    LAPILLI_CHECK_EQ(std::get<WorkflowDiagnostic>(error.operation_error).message,
                     "operation failed");
    LAPILLI_CHECK_EQ(knowledge::cases::read_bytes(file), bytes);
}
constexpr auto kQueue =
    "serialize repository mutations across ontology directories after an exception";
LAPILLI_TEST(kQueue) {
    knowledge::cases::Directory dir;
    const auto root = lapilli::fs::to_utf8(dir.scratch_path());
    const auto failure = with_domain_workflow_lock<int>(
        root, "one", []() -> WorkflowResult<int> { throw std::runtime_error("fixture"); });
    LAPILLI_CHECK(!failure);
    std::atomic<int> active = 0;
    std::atomic<int> finished = 0;
    std::atomic<bool> concurrent = false;
    auto write = [&](std::string_view name) {
        const auto value = with_domain_workflow_lock<int>(root, name, [&]() -> WorkflowResult<int> {
            if (++active != 1) concurrent = true;
            std::this_thread::yield();
            --active;
            return 1;
        });
        if (value) finished += *value;
    };
    std::vector<std::jthread> tasks;
    for (int i = 0; i < 8; ++i) tasks.emplace_back(write, i % 2 == 0 ? "one" : "two");
    tasks.clear();
    LAPILLI_CHECK(!concurrent.load());
    LAPILLI_CHECK_EQ(finished.load(), 8);
}
} // namespace
} // namespace anatomia::domains
