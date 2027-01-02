#pragma once

#include "domains/authoring/types.hpp"
#include "domains/workflow/spec_store.hpp"

#include <lapilli/json.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::web {

// Reads the members of a request body in the order Node does. The first problem is kept and
// every later read returns an empty value, so callers check failed() once at the end.
class BodyReader {
public:
    [[nodiscard]] bool failed() const noexcept { return error_.has_value(); }
    // The message of the first problem. Call only after failed().
    [[nodiscard]] const std::string& error() const { return error_.value(); }
    void fail(std::string message);

    // A trimmed, non-empty string.
    std::string required(const lapilli::Json* value, std::string_view name);
    // Trimmed, non-empty strings. A missing or null list is empty.
    std::vector<std::string> optional_strings(const lapilli::Json* value, std::string_view name);
    // Number(value) as a positive integer, or the fallback for a missing, null or empty value.
    double group_size(const lapilli::Json* value, double fallback = 3);

    std::vector<domains::DomainDraft> drafts(const lapilli::Json* value);
    std::vector<std::string> override_names(const lapilli::Json* value);
    std::vector<domains::ApprovedOrphanDomainProposal> proposals(const lapilli::Json* value);

private:
    bool object(const lapilli::Json* value, std::string_view name);
    std::vector<std::string> strings(const lapilli::Json* value, std::string_view name);
    std::size_t position(const lapilli::Json* value, std::string_view name);
    domains::DomainDraft draft(const lapilli::Json* value, const std::string& name);
    domains::discovery::OrphanFunctionLocation location(const lapilli::Json& value,
                                                        const std::string& name);
    domains::ApprovedOrphanDomainProposal proposal(const lapilli::Json& value,
                                                   const std::string& name);

    std::optional<std::string> error_;
};

// body[name] on a value other than null. Values without members give nullptr.
[[nodiscard]] const lapilli::Json* body_member(const lapilli::Json& body, std::string_view name);

} // namespace anatomia::web
