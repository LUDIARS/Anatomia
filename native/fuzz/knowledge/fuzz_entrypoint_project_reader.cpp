#include "knowledge/entrypoint/project_reader.hpp"
#include "knowledge/projection_fixture.hpp"

// The first field is always the actual manifest, followed by the project log.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) noexcept {
    using namespace anatomia::knowledge;
    try {
        cases::ProjectionFixture input(data, size);
        input.put("generated/anatomia/entrypoint-graph.json", input.next_field(), true);
        input.put("domain-map/demo.knowledge.jsonl", input.next_field());
        const auto result = read_project_entry_point_inspection(input.project_data());
        if (!result)
            cases::check_rejection(result.error());
        else if (!result->manifest || result->source_revision.empty() ||
                 result->stale != !result->stale_reasons.empty())
            std::abort();
        return 0;
    } catch (...) {
        std::abort();
    }
}
