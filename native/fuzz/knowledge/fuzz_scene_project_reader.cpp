#include "knowledge/projection_fixture.hpp"
#include "knowledge/scene/project_reader.hpp"

// The first field is always the actual manifest, followed by the project log and links.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) noexcept {
    using namespace anatomia::knowledge;
    try {
        cases::ProjectionFixture input(data, size);
        input.put("generated/anatomia/scene-manifest.json", input.next_field(), true);
        input.put("domain-map/demo.knowledge.jsonl", input.next_field());
        input.put("spec-links.json", input.next_field());
        input.put("scene-annotations/note.md", input.next_field());
        const auto result = read_project_scene_inspection(input.project_data());
        if (!result)
            cases::check_rejection(result.error());
        else if (result->manifest.scenes.size() != result->scenes.size() ||
                 result->stale != !result->stale_reasons.empty())
            std::abort();
        return 0;
    } catch (...) {
        std::abort();
    }
}
