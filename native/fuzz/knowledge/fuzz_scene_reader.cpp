#include "knowledge/projection_fixture.hpp"
#include "knowledge/scene/reader.hpp"

#include <lapilli/text.hpp>

// Use separate bytes for the saved projection, the editable OKF note and the JSON annotation.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) noexcept {
    using namespace anatomia::knowledge;
    try {
        cases::ProjectionFixture input(data, size);
        input.put("scene-manifest.json", input.next_field(), true);
        input.put("scene-annotations/note.md", input.next_field());
        const auto annotation =
            lapilli::json::try_parse(lapilli::text::sanitize_utf8(input.next_field()));
        const auto checked = validate_scene_annotation(annotation.value_or(anatomia::Json{}));
        if (!checked)
            cases::check_rejection(checked.error());
        else if (checked->scene_id.empty())
            std::abort();
        const auto root = lapilli::fs::from_utf8(input.project_data().root_path) / "spec/data";
        const auto notes = read_scene_annotations(lapilli::fs::to_utf8(root / "scene-annotations"));
        if (!notes) cases::check_rejection(notes.error());
        auto overlay = notes ? *notes : std::vector<SceneAnnotation>{};
        if (checked) overlay.push_back(*checked);
        const auto view =
            read_scene_manifest(lapilli::fs::to_utf8(root / "scene-manifest.json"), {}, overlay);
        if (!view)
            cases::check_rejection(view.error());
        else if (view->stale || view->scenes.size() != view->manifest.scenes.size())
            std::abort();
        return 0;
    } catch (...) {
        std::abort();
    }
}
