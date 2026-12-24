#include "artifact_writer.hpp"

#include "common/js/text.hpp"
#include "generation.hpp"
#include "persistence.hpp"

#include <stdexcept>

namespace anatomia::knowledge {
namespace {
bool path_less(std::string_view left, std::string_view right) {
    const auto order = js::locale_compare(left, right);
    if (!order) throw std::runtime_error(std::string{js::to_string(order.error())});
    return *order < 0;
}
} // namespace

KnowledgeResult<GeneratedWriteResult> write_generated_artifacts(
    const GeneratedWriteRequest& request) noexcept {
    try {
        return detail::publish(request, path_less);
    } catch (const std::exception& error) {
        return detail::failure(KnowledgeError::Io, error.what());
    } catch (...) {
        return detail::failure(KnowledgeError::Io, "generated artifact write failed");
    }
}

} // namespace anatomia::knowledge
