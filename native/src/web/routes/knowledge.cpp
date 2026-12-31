#include "web/routes/knowledge.hpp"

#include "domains/authoring/document.hpp"
#include "domains/retune/json_diagnostic.hpp"
#include "knowledge/application/manager_port.hpp"

#include <lapilli/text.hpp>

namespace anatomia::web::detail {
using knowledge::KnowledgeError;
using knowledge::KnowledgeFailure;

KnowledgeFailure bad_request(std::string message) {
    return {KnowledgeError::InvalidInput, std::move(message), {}};
}

KnowledgeResult<knowledge::KnowledgeApplicationService> knowledge_service(
    project::ProjectManager& manager, std::string_view id) {
    auto port = knowledge::knowledge_port_from_manager(manager, id);
    if (!port) return Unexpected{port.error()};
    return knowledge::KnowledgeApplicationService::create(std::move(*port));
}

KnowledgeResult<lapilli::Json> json_body(const RouteRequest& request) {
    // The UTF-8 decoder of the Fetch API drops a leading byte order mark.
    constexpr std::string_view kMark = "\xef\xbb\xbf";
    auto text = lapilli::text::sanitize_utf8(request.http.body);
    if (text.starts_with(kMark)) text.erase(0, kMark.size());
    try {
        return lapilli::json::parse(text);
    } catch (const lapilli::json::JsonError& error) {
        return Unexpected{bad_request(domains::retune::detail::syntax_error(text, error.what()))};
    }
}

KnowledgeResult<const lapilli::Json*> body_field(const lapilli::Json& body, std::string_view key) {
    if (body.is_null())
        return Unexpected{
            bad_request("Cannot read properties of null (reading '" + std::string{key} + "')")};
    if (!body.is_object() || !body.contains(key)) return nullptr;
    return &body.at(key);
}

KnowledgeResult<bool> has_field(const lapilli::Json& body, std::string_view key) {
    if (!body.is_structured())
        return Unexpected{bad_request("Cannot use 'in' operator to search for '" +
                                      std::string{key} + "' in " +
                                      domains::authoring::text_value(body))};
    return body.is_object() && body.contains(key);
}

bool mentions(std::string_view message, std::string_view lowercase) {
    return lapilli::text::ascii_lower(message).find(lowercase) != std::string::npos;
}

bool names_unknown_project(std::string_view message) {
    return mentions(message, "unknown project") || mentions(message, "no such project");
}

} // namespace anatomia::web::detail
