#include "log.hpp"

#include "canonical_json.hpp"
#include "log_record.hpp"
#include "persistence.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>

#include <array>
#include <filesystem>
#include <functional>
#include <mutex>
#include <set>
#include <utility>

namespace anatomia::knowledge {
namespace {

// Retain the order of Node diagnostics when several fields are missing.
std::string_view shape_error(const Json& value) {
    if (!value.is_object()) return " must be an object";
    if (!value.contains("schemaVersion") ||
        value.at("schemaVersion") != KnowledgeTransaction::kSchemaVersion) {
        return " has unknown schema";
    }
    if (!value.contains("transactionId") || !value.at("transactionId").is_string() ||
        value.at("transactionId") == "")
        return " has no transactionId";
    if (!value.contains("operations") || !value.at("operations").is_array())
        return " has no operations";
    if (!value.contains("transactionHash") || !value.at("transactionHash").is_string())
        return " has no hash";
    return {};
}

KnowledgeStatus verify_record(const Json& value, const std::optional<std::string>& head,
                              std::string_view line, const std::string& label) {
    const auto error = shape_error(value);
    if (!error.empty())
        return detail::knowledge_failure(KnowledgeError::InvalidLog, label + std::string{error});
    auto bytes = canonical_json(value);
    if (!bytes) return Unexpected{bytes.error()};
    if (*bytes != line)
        return detail::knowledge_failure(KnowledgeError::InvalidLog,
                                         label + " is not canonical JSON");
    if (!value.contains("previousHead") ||
        (head ? value.at("previousHead") != *head : !value.at("previousHead").is_null())) {
        return detail::knowledge_failure(KnowledgeError::InvalidLog, label + " breaks hash chain");
    }
    // Hash the original fields, including unknown extensions, before mapping to native types.
    Json payload = value;
    payload.erase("transactionHash");
    const auto canonical = canonical_json(payload);
    if (!canonical) return Unexpected{canonical.error()};
    if (value.at("transactionHash") != detail::sha256_digest(*canonical)) {
        return detail::knowledge_failure(KnowledgeError::InvalidLog,
                                         label + " has invalid transaction hash");
    }
    return std::monostate{};
}

// Reject malformed input before converting the typed operations or mutating the graph.
KnowledgeResult<KnowledgeTransaction> parse_line(std::string_view line, const std::string& label,
                                                 lorica::input_budget& budget,
                                                 const std::optional<std::string>& head,
                                                 std::set<std::string>& ids) {
    if (line.empty())
        return detail::knowledge_failure(KnowledgeError::InvalidLog, label + " is empty");
    Json parsed;
    try {
        parsed = lapilli::json::parse(line, budget);
    } catch (const lapilli::json::JsonError&) {
        return detail::knowledge_failure(KnowledgeError::InvalidLog, label + " is invalid JSON");
    }
    auto status = verify_record(parsed, head, line, label);
    if (!status) return Unexpected{status.error()};
    const auto& id = parsed.at("transactionId").get_ref<const std::string&>();
    if (!ids.insert(id).second)
        return detail::knowledge_failure(KnowledgeError::InvalidLog, "duplicate transaction " + id);
    return detail::read_transaction(parsed);
}

// Charge all JSONL lines to the same input budget. A failure discards the whole local graph.
KnowledgeResult<KnowledgeGraph> replay_log(std::string_view text) {
    KnowledgeGraph state;
    if (text.empty()) return state;
    if (!text.ends_with('\n'))
        return detail::knowledge_failure(KnowledgeError::InvalidLog,
                                         "knowledge log must end with LF");
    if (text.contains('\r'))
        return detail::knowledge_failure(KnowledgeError::InvalidLog,
                                         "knowledge log must use LF line endings");
    std::set<std::string> ids;
    lorica::input_budget budget{
        lapilli::json::JsonLimits{.max_bytes = text.size(), .max_elements = text.size()}.budget()};
    for (std::size_t index = 1; !text.empty(); ++index) {
        const std::string label = "knowledge line " + std::to_string(index);
        const auto line = text.substr(0, text.find('\n'));
        text.remove_prefix(line.size() + 1);
        auto transaction = parse_line(line, label, budget, state.head, ids);
        if (!transaction) return Unexpected{transaction.error()};
        const auto status = detail::apply_transaction(state, *transaction);
        if (!status) return Unexpected{status.error()};
        state.head = transaction->transaction_hash;
        state.transactions.push_back(std::move(*transaction));
    }
    return state;
}

KnowledgeResult<KnowledgeTransaction> append_transaction(
    const std::filesystem::path& path, const KnowledgeTransactionDraft& draft,
    std::optional<std::string_view> expected_head) {
    auto bytes = detail::read_optional(path).value_or("");
    const auto before = replay_knowledge_log(bytes);
    if (!before) return Unexpected{before.error()};
    if (before->head != expected_head) {
        KnowledgeHeadConflictError conflict{std::optional<std::string>{expected_head},
                                            before->head};
        return Unexpected{KnowledgeFailure{KnowledgeError::HeadConflict,
                                           "knowledge head conflict: expected " +
                                               conflict.expected_head.value_or("<empty>") +
                                               ", got " + conflict.actual_head.value_or("<empty>"),
                                           std::move(conflict)}};
    }
    auto transaction = materialize_transaction(draft, expected_head);
    if (!transaction) return transaction;
    const auto record = canonical_json(detail::transaction_record(*transaction));
    if (!record) return Unexpected{record.error()};
    bytes.append(*record).push_back('\n');
    const auto candidate = replay_knowledge_log(bytes);
    if (!candidate) return Unexpected{candidate.error()};
    lapilli::fs::write_file_atomic(path, bytes);
    return transaction;
}

} // namespace

KnowledgeResult<KnowledgeTransaction> materialize_transaction(
    const KnowledgeTransactionDraft& draft, std::optional<std::string_view> previous_head) {
    try {
        KnowledgeTransaction transaction{draft, std::optional<std::string>{previous_head}, {}};
        const auto record = canonical_json(detail::transaction_record(transaction));
        if (!record) return Unexpected{record.error()};
        transaction.transaction_hash = detail::sha256_digest(*record);
        return transaction;
    } catch (const lapilli::crypto::CryptoError& error) {
        return detail::knowledge_failure(KnowledgeError::Digest, error.what());
    } catch (const std::out_of_range& error) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput, error.what());
    }
}

KnowledgeResult<KnowledgeGraph> replay_knowledge_log(std::string_view text) noexcept {
    try {
        return replay_log(text);
    } catch (const lapilli::crypto::CryptoError& error) {
        return detail::knowledge_failure(KnowledgeError::Digest, error.what());
    } catch (const std::exception& error) {
        return detail::knowledge_failure(KnowledgeError::InvalidLog, error.what());
    } catch (...) {
        return detail::knowledge_failure(KnowledgeError::InvalidLog, "knowledge log replay failed");
    }
}

KnowledgeResult<KnowledgeTransaction> write_knowledge_transaction(
    std::string_view path, const KnowledgeTransactionDraft& draft,
    std::optional<std::string_view> expected_head) noexcept {
    try {
        // Bound the in-process queue storage regardless of how many distinct projects are opened.
        // Wait locally before trying the cross-process Node-compatible lock.
        static std::array<std::mutex, 64> queues;
        const std::lock_guard guard{queues[std::hash<std::string_view>{}(path) % queues.size()]};
        auto target = lapilli::fs::from_utf8(path);
        if (target.has_parent_path()) std::filesystem::create_directories(target.parent_path());
        const detail::FileLock lock{lapilli::fs::from_utf8(std::string{path} + ".lock")};
        if (!lock.owns_lock())
            return detail::knowledge_failure(KnowledgeError::Conflict,
                                             "knowledge log is locked: " + std::string{path});
        return append_transaction(target, draft, expected_head);
    } catch (const std::exception& error) {
        return detail::knowledge_failure(KnowledgeError::Io, error.what());
    } catch (...) {
        return detail::knowledge_failure(KnowledgeError::Io, "knowledge log write failed");
    }
}

} // namespace anatomia::knowledge
