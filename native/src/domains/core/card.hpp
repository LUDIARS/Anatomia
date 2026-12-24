// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/detect.hpp"
#include "domains/core/engine.hpp"
#include "domains/core/error.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {
class ICacheStore;
} // namespace anatomia::cache

namespace anatomia::domains {

inline constexpr std::string_view kCardPromptVersion = "2";
using LLMClient = std::function<Expected<std::string, DomainDiagnostic>(std::string_view prompt)>;

// Distilled semantic ownership stored under a model- and prompt-specific key.
struct DomainCard {
    enum class Complexity { Low, Medium, High };

    std::string domain;
    std::string summary;
    std::vector<std::string> rules;
    std::vector<AnchorId> key_anchors;
    std::vector<std::string> spec_refs;
    Complexity complexity = Complexity::Medium;
    std::string cache_key;
};

using CardCache = cache::ICacheStore;

// The model id distinguishes cached answers to identical prompts.
struct CardGenOptions {
    std::optional<std::string> model_id;
};

// Create an isolated in-memory store.
[[nodiscard]] std::shared_ptr<CardCache> create_card_cache();

// Hash the sorted implementor identities as UTF-8.
[[nodiscard]] Expected<std::string, DomainError> merkle_hash(std::span<const AnchorId> anchors);

// Resolve graph names and locations in the stable prompt order.
[[nodiscard]] Expected<std::string, DomainDiagnostic> assemble_prompt(
    std::string_view domain, const DetectionResult& result, const graph::CodeGraphQuery& graph);

// Only misses invoke the injected client. The optional store is borrowed for this call.
[[nodiscard]] Expected<DomainCard, DomainDiagnostic> generate_card(
    std::string_view domain, const DetectionResult& result, const graph::CodeGraphQuery& graph,
    const LLMClient& llm, CardCache* cache = nullptr,
    const CardGenOptions& options = CardGenOptions{});

} // namespace anatomia::domains
