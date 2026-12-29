#include "canonical_json.hpp"

#include "persistence.hpp"

#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace anatomia::knowledge {
namespace {

KnowledgeStatus append_value(const Json& value, std::string& bytes);

// Sort references, never the original ordered object. Integer-looking keys participate in the
// same UTF-16 sort as every other key (unlike JSON.stringify on the object itself).
KnowledgeStatus append_object(const Json& object, std::string& bytes) {
    std::vector<Json::const_iterator> members;
    for (auto it = object.cbegin(); it != object.cend(); ++it) members.push_back(it);
    std::ranges::sort(members, [](const auto& a, const auto& b) {
        return lapilli::text::js_compare(a.key(), b.key()) < 0;
    });
    bytes += '{';
    for (const auto& member : members) {
        if (bytes.back() != '{') bytes += ',';
        lapilli::json::append_json_string(bytes, member.key());
        bytes += ':';
        const auto status = append_value(*member, bytes);
        if (!status) return status;
    }
    bytes += '}';
    return std::monostate{};
}

KnowledgeStatus append_array(const Json& value, std::string& bytes) {
    bytes += '[';
    for (const auto& element : value) {
        if (bytes.back() != '[') bytes += ',';
        const auto status = append_value(element, bytes);
        if (!status) return status;
    }
    bytes += ']';
    return std::monostate{};
}

// JSON.stringify converts non-finite values to null. Canonical knowledge hashes reject them.
KnowledgeStatus append_value(const Json& value, std::string& bytes) {
    if (value.is_object()) return append_object(value, bytes);
    if (value.is_array()) return append_array(value, bytes);
    if (value.is_number() && !std::isfinite(lapilli::json::js_number_value(value))) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                         "canonical JSON rejects non-finite numbers");
    } else if (value.is_binary() || value.is_discarded()) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                         value.is_binary()
                                             ? "canonical JSON rejects non-plain object Uint8Array"
                                             : "canonical JSON rejects undefined");
    } else {
        bytes += lapilli::json::stringify(value);
    }
    return std::monostate{};
}

} // namespace

KnowledgeResult<std::string> canonical_json(const Json& value) {
    std::string bytes;
    const auto status = append_value(value, bytes);
    if (!status) return Unexpected{status.error()};
    return bytes;
}

} // namespace anatomia::knowledge
