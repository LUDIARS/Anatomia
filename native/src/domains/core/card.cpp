#include "domains/core/card.hpp"

#include "cache/store.hpp"
#include "graph/query.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <format>

namespace anatomia::domains {
namespace {
using Strings = std::vector<std::string>;
constexpr std::array<std::string_view, 3> kComplexity{"low", "medium", "high"};
Strings sorted_anchors(std::span<const AnchorId> anchors) {
    Strings result;
    for (const auto& anchor : anchors) result.push_back(anchor.value);
    std::ranges::sort(result, [](const auto& lhs, const auto& rhs) {
        return lapilli::text::js_compare(lhs, rhs) < 0;
    });
    return result;
}
std::string js_string(const Json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_object()) return "[object Object]";
    if (!value.is_array()) return lapilli::json::stringify(value);
    Strings parts;
    for (const auto& item : value) parts.push_back(item.is_null() ? "" : js_string(item));
    return lapilli::text::js_join(parts, ",");
}
Strings string_array(const Json& value, std::string_view key) {
    Strings result;
    if (value.contains(key) && value.at(key).is_array())
        for (const auto& item : value.at(key)) result.push_back(js_string(item));
    return result;
}
DomainCard decode_card(const Json& value, std::string fallback) {
    DomainCard card;
    card.summary = value.contains("summary") && value.at("summary").is_string()
                       ? value.at("summary").get<std::string>()
                       : std::move(fallback);
    card.rules = string_array(value, "rules");
    card.spec_refs = string_array(value, "specRefs");
    if (value.contains("complexity")) {
        if (value.at("complexity") == "high") card.complexity = DomainCard::Complexity::High;
        if (value.at("complexity") == "low") card.complexity = DomainCard::Complexity::Low;
    }
    return card;
}
DomainCard parse_response(std::string_view text) {
    const auto start = text.find('{');
    const auto end = text.rfind('}');
    auto fallback = lapilli::text::js_slice(lapilli::text::js_trim(text), 0, 280);
    if (start != std::string_view::npos && end != std::string_view::npos && end > start) {
        if (const auto json = lapilli::json::try_parse(text.substr(start, end - start + 1)))
            return decode_card(*json, std::move(fallback));
    }
    return decode_card(Json::object(), std::move(fallback));
}
// A stored card also carries the anchor list and cache key, unlike a completion response.
DomainCard restore_card(const Json& hit) {
    auto card = decode_card(hit, "");
    card.domain = hit.at("domain").get<std::string>();
    card.cache_key = hit.at("cacheKey").get<std::string>();
    for (const auto& id : string_array(hit, "keyAnchors")) card.key_anchors.push_back({id});
    return card;
}
Json card_record(const DomainCard& card, const Strings& anchors) {
    return Json{{"domain", card.domain},
                {"summary", card.summary},
                {"rules", card.rules},
                {"keyAnchors", anchors},
                {"specRefs", card.spec_refs},
                {"complexity", kComplexity.at(static_cast<std::size_t>(card.complexity))},
                {"cacheKey", card.cache_key}};
}
// Digest failures have only a category. Preserve cache diagnostics, including empty messages.
Unexpected<DomainDiagnostic> card_failure(DomainError code,
                                          std::optional<std::string_view> detail = std::nullopt) {
    return Unexpected(DomainDiagnostic{code, std::string(detail ? *detail : to_string(code))});
}
} // namespace
std::shared_ptr<CardCache> create_card_cache() { return cache::create_memory_store(); }
Expected<std::string, DomainError> merkle_hash(std::span<const AnchorId> anchors) {
    try {
        return lapilli::crypto::sha256_hex(lapilli::text::js_join(sorted_anchors(anchors), "\n"));
    } catch (const std::exception&) {
        return Unexpected(DomainError::DigestFailed);
    }
}
// Sort anchor identities before looking up locations. Missing nodes retain their anchor.
Expected<std::string, DomainDiagnostic> assemble_prompt(std::string_view domain,
                                                        const DetectionResult& result,
                                                        const graph::CodeGraphQuery& graph) {
    if (auto valid = assert_semantic_detection_result(result); !valid)
        return Unexpected(valid.error());
    Strings lines{std::format("Domain: {}", domain),
                  std::format("Implementing functions ({}):", result.implementors.size())};
    for (const auto& id : sorted_anchors(result.implementors)) {
        const auto* node = graph.get_node({id});
        if (node) {
            lines.push_back(std::format("  - {} [anchor={}] @ {}:{}", node->name, id,
                                        node->source_range.file_path,
                                        node->source_range.start.line));
        } else {
            lines.push_back(std::format("  - <unknown> [anchor={}]", id));
        }
    }
    lines.push_back(std::format("Violations ({}):", result.violations.size()));
    constexpr std::array<std::string_view, 3> kLevels{"error", "warning", "info"};
    for (const auto& violation : result.violations)
        lines.push_back(std::format("  - [{}] {}: {}",
                                    kLevels.at(static_cast<std::size_t>(violation.severity)),
                                    violation.rule_id, violation.evidence));
    lines.push_back(result.conforms ? "Conforms: true" : "Conforms: false");
    lines.emplace_back();
    lines.emplace_back(
        "Return a JSON object with fields: summary (string), rules (string[]), specRefs "
        "(string[]), complexity ('low'|'medium'|'high').");
    return lapilli::text::js_join(lines, "\n");
}
// Reject policy ownership before cache access and invoke the client only on a miss.
Expected<DomainCard, DomainDiagnostic> generate_card(std::string_view domain,
                                                     const DetectionResult& result,
                                                     const graph::CodeGraphQuery& graph,
                                                     const LLMClient& llm, CardCache* cache,
                                                     const CardGenOptions& options) {
    if (auto valid = assert_semantic_detection_result(result); !valid)
        return Unexpected(valid.error());
    const auto hash = merkle_hash(result.implementors);
    if (!hash) return card_failure(hash.error());
    try {
        const auto key =
            cache::versioned_key(std::string(domain) + '\0' + *hash,
                                 options.model_id.value_or("default"), kCardPromptVersion);
        if (cache) {
            if (const auto hit = cache->get(key)) {
                return restore_card(*hit);
            }
        }
        const auto prompt = assemble_prompt(domain, result, graph);
        if (!prompt) return Unexpected(prompt.error());
        const auto output = llm(*prompt);
        if (!output) return Unexpected(output.error());
        auto card = parse_response(*output);
        card.domain = domain;
        card.cache_key = key;
        const auto anchors = sorted_anchors(result.implementors);
        for (const auto& id : anchors) card.key_anchors.push_back({id});
        if (cache) {
            const auto saved = cache->set(key, card_record(card, anchors));
            if (!saved) return card_failure(DomainError::CacheFailed, saved.error());
        }
        return card;
    } catch (const std::exception& error) {
        return card_failure(DomainError::CacheFailed, error.what());
    }
}
} // namespace anatomia::domains
