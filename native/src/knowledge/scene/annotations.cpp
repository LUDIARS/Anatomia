#include "knowledge/base/okf_parser.hpp"
#include "knowledge/persistence.hpp"
#include "knowledge/scene/reader.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <filesystem>

namespace anatomia::knowledge {
namespace {
std::optional<std::string> annotation_text(const Json& fields, std::string_view key) {
    if (fields.contains(key) && fields.at(key).is_string())
        return fields.at(key).get_ref<const std::string&>();
    return {};
}

// Inspect all source fields before copying only the editable annotation text.
KnowledgeResult<SceneAnnotation> read_note(const std::string& path,
                                           const OkfParserOptions& options) {
    const auto document = parse_okf_file(path, options);
    if (!document)
        return detail::knowledge_failure(document.error().code == OkfError::ReadFailed
                                             ? KnowledgeError::Io
                                             : KnowledgeError::InvalidInput,
                                         document.error().message);
    if (document->route != ParsedOkfDocument::Route::SceneAnnotation)
        return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                         "invalid scene annotation route: " + path);
    const auto& fields = document->profile.raw.at("x-anatomia");
    for (const auto& [key, val] : fields.items()) {
        if (key != "kind" && key != "id" && key != "scene-id" && key != "label" &&
            key != "description" && key != "review-note")
            return detail::knowledge_failure(
                KnowledgeError::InvalidInput,
                "scene annotation cannot override authoritative field " + key);
    }
    SceneAnnotation annotation;
    if (fields.contains("scene-id") && !fields.at("scene-id").is_null()) {
        const auto& id = fields.at("scene-id");
        annotation.scene_id =
            id.is_string() ? id.get_ref<const std::string&>() : lapilli::json::stringify(id);
    }
    annotation.label = annotation_text(fields, "label");
    annotation.description = annotation_text(fields, "description");
    annotation.review_note = annotation_text(fields, "review-note");
    return validate_scene_annotation(annotation);
}
} // namespace

// Read Markdown names in UTF-16 order so later notes win for repeated scene IDs.
KnowledgeResult<std::vector<SceneAnnotation>> read_scene_annotations(
    std::string_view annotation_root) noexcept {
    try {
        const auto root = lapilli::fs::from_utf8(annotation_root);
        std::error_code error;
        const std::filesystem::directory_iterator entries{root, error};
        std::vector<SceneAnnotation> notes;
        if (error == std::errc::no_such_file_or_directory) return notes;
        if (error) return detail::knowledge_failure(KnowledgeError::Io, error.message());
        std::vector<std::string> names;
        for (const auto& entry : entries) {
            const auto name = lapilli::fs::to_utf8(entry.path().filename());
            if (name.ends_with(".md")) names.push_back(name);
        }
        std::ranges::sort(names, lapilli::text::JsLess{});
        OkfParserOptions options;
        options.annotation_root = std::string{annotation_root};
        for (const auto& name : names) {
            const auto path = lapilli::fs::to_utf8(root / lapilli::fs::from_utf8(name));
            auto annotation = read_note(path, options);
            if (!annotation) return Unexpected{annotation.error()};
            notes.push_back(std::move(*annotation));
        }
        return notes;
    } catch (const std::filesystem::filesystem_error& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput, ex.what());
    }
}
} // namespace anatomia::knowledge
