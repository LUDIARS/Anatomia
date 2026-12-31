#pragma once

#include "mcp/registry.hpp"

#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::mcp {

// The JSON-RPC side of the server: one line in, at most one line out.
// Thread-safety: thread-compatible, non-reentrant. Requests are answered in arrival order.
class Session {
public:
    // Borrows the context for the lifetime of the session.
    explicit Session(const ToolContext& context) : context_(context) {}

    // nullopt for a notification, a response or a line that is no JSON-RPC message.
    [[nodiscard]] std::optional<std::string> handle(std::string_view line) const;

private:
    const ToolContext& context_;
};

// Serve newline-delimited messages until the input ends. A last line without its newline is
// not a message.
void serve(const Session& session, std::istream& input, std::ostream& output);

} // namespace anatomia::mcp
