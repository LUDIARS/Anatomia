#pragma once

#include "common/expected.hpp"

#include <lapilli/http/client.hpp>
#include <lapilli/json.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>

namespace anatomia::web {

// Name one message and, if it carries several files, the wanted one.
struct DiscordAttachmentRequest {
    std::string message_url;
    std::optional<std::string> attachment_id;
    std::optional<std::string> attachment_name;
};

struct DownloadedDiscordAttachment {
    std::string id;
    std::string name;
    std::size_t size = 0;
    // The value Discord reported, or null.
    lapilli::Json content_type;
    std::string source_label;
    std::string text;
};

// The status belongs to the HTTP answer. The message never holds the token or a signed address.
struct DiscordAttachmentFailure {
    int status = 502;
    std::string message;
};

using DiscordFetch =
    std::function<lapilli::http::ClientResponse(const lapilli::http::ClientRequest&)>;

// Fetches one Markdown or text file. The token goes only to the Discord API lookup. Every
// download address, redirects included, must be on the trusted CDN hosts.
class DiscordAttachmentLoader {
public:
    static constexpr std::size_t kMaxBytes = std::size_t{5} * 1024 * 1024;

    explicit DiscordAttachmentLoader(std::string bot_token,
                                     DiscordFetch fetch = lapilli::http::fetch,
                                     std::size_t max_bytes = kMaxBytes);
    [[nodiscard]] Expected<DownloadedDiscordAttachment, DiscordAttachmentFailure> download(
        const DiscordAttachmentRequest& request) const;

private:
    std::string token_;
    DiscordFetch fetch_;
    std::size_t max_bytes_;
};

} // namespace anatomia::web
