#pragma once

#include "knowledge/application/service.hpp"
#include "knowledge/error.hpp"
#include "web/routes/app.hpp"

#include <string>
#include <string_view>

namespace anatomia::web::detail {

inline constexpr std::string_view kManagerRequired = "project management requires manager mode";

// The outcome of a body or service step: a failure carries the text of the Node exception.
template <class T>
using KnowledgeResult = knowledge::KnowledgeResult<T>;

// Open the project's knowledge service over the manager borrowed from the app.
[[nodiscard]] KnowledgeResult<knowledge::KnowledgeApplicationService> knowledge_service(
    project::ProjectManager& manager, std::string_view id);

// `await c.req.json()`: a syntax failure keeps the message of JSON.parse.
[[nodiscard]] KnowledgeResult<lapilli::Json> json_body(const RouteRequest& request);
// `body.key`, where null is undefined's only container that throws. Absent fields are null
// pointers.
[[nodiscard]] KnowledgeResult<const lapilli::Json*> body_field(const lapilli::Json& body,
                                                               std::string_view key);
// `key in body`, which throws for primitives.
[[nodiscard]] KnowledgeResult<bool> has_field(const lapilli::Json& body, std::string_view key);

[[nodiscard]] knowledge::KnowledgeFailure bad_request(std::string message);
[[nodiscard]] bool names_unknown_project(std::string_view message);
// Case-insensitive ASCII search, as the /i patterns that classify error texts use.
[[nodiscard]] bool mentions(std::string_view message, std::string_view lowercase);

} // namespace anatomia::web::detail
