#pragma once

#include "common/expected.hpp"
#include "domains/authoring/draft.hpp"
#include "domains/authoring/types.hpp"
#include "web/discord_attachment.hpp"

#include <lapilli/json.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::web {

// What the learning flow uses beyond the project registry. Tests install their own.
struct FlowServices {
    // Absent when only the stub model is configured. Drafting then fails instead of guessing.
    std::optional<domains::DraftCompletion> draft_llm;
    std::string draft_model_id;
    std::shared_ptr<cache::ICacheStore> draft_cache;
    std::shared_ptr<cache::ICacheStore> orphan_proposal_cache;
    // Absent until a bot token is configured.
    std::optional<DiscordAttachmentLoader> discord;
};

// Held by the server. Resolved from its environment before the first use when empty.
struct FlowState {
    std::shared_ptr<FlowServices> services;
};

// A refusal with the HTTP status the draft routes answer.
struct DraftFailure {
    int status = 500;
    std::string message;
};
template <class T>
using DraftResult = Expected<T, DraftFailure>;

// The evidence behind a proposal. The anchors take part only in its snapshot.
struct DraftEvidence {
    domains::DraftInputs inputs;
    std::vector<std::string> source_anchors;
};

struct DraftSource {
    DraftEvidence evidence;
    std::optional<DownloadedDiscordAttachment> attachment;
};

struct DraftOptions {
    bool no_llm = false;
    std::vector<std::string> only;
};

[[nodiscard]] DraftOptions parse_draft_options(const lapilli::Json& body);
[[nodiscard]] DraftEvidence draft_evidence(const core::AnalysisContext& ctx);
// The configured model, or the refusal which names the ways out.
[[nodiscard]] DraftResult<domains::DraftCompletion> real_llm(const FlowServices& services);
// Fingerprint the evidence. Neither the order of the records nor updatedAt changes it.
[[nodiscard]] std::string draft_snapshot_id(const DraftEvidence& evidence,
                                            std::span<const domains::EditableDomainDef> existing);
// Download and parse the attachment which the body names.
[[nodiscard]] DraftResult<DraftSource> draft_source_from_discord(const lapilli::Json& body,
                                                                 const FlowServices& services);
// Append a read-only proposal to the response. The snapshot can cover other evidence than the
// drafts: the approval of an attachment is checked against the project's own analysis.
[[nodiscard]] DraftResult<lapilli::Json> propose_drafts(
    lapilli::Json response, const DraftSource& source, const DraftEvidence& snapshot,
    const std::string& dir, const DraftOptions& options, const FlowServices& services);

} // namespace anatomia::web
