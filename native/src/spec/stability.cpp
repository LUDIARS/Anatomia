#include "spec/stability.hpp"

#include "spec/input.hpp"

#include <filesystem>
#include <system_error>

namespace anatomia::spec {
namespace {
using lapilli::fs::from_utf8;
using lapilli::fs::ReadStatus;
using StateResult = Expected<LinkStabilityState, SpecDiagnostic>;

// Decode the v1 observation fields without coercing booleans to JS numbers.
StateResult decode_stability(const Json& doc, const std::string& file) {
    const auto malformed = Unexpected(SpecDiagnostic{
        SpecError::MalformedStability, "link-stability: unsupported or malformed file at " + file});
    if (!doc.contains("version") || doc.at("version") != 1 || !doc.contains("entries") ||
        !doc.at("entries").is_structured())
        return malformed;
    LinkStabilityState state;
    for (const auto& [key, row] : doc.at("entries").items()) {
        if (!row.contains("streak") || !row.at("streak").is_number() ||
            !row.contains("lastConfidence") || !row.at("lastConfidence").is_number() ||
            !row.contains("lastFingerprint") || !row.at("lastFingerprint").is_string())
            return malformed;
        state.set(key, {row.at("streak").get<double>(), row.at("lastConfidence").get<double>(),
                        row.at("lastFingerprint").get<std::string>()});
    }
    return state;
}
} // namespace

std::string link_stability_path(std::string_view repo_root) {
    return input::path::join(repo_root, ".anatomia/link-stability.json");
}

// Each proposal observes the previous analysis, including duplicate pairs in this input.
LinkStabilityState update_stability(const LinkStabilityState& state, std::span<const Link> links,
                                    std::string_view fingerprint) {
    LinkStabilityState next;
    for (const auto& link : links) {
        if (link.evidence == LinkEvidence::Explicit) continue;
        const auto key = link.from.value + "::" + link.to;
        const auto* prior = state.get(key);
        if (prior && prior->last_fingerprint == fingerprint) {
            next.set(key, *prior);
            continue;
        }
        const auto streak =
            prior && link.confidence >= prior->last_confidence ? prior->streak + 1 : 1;
        next.set(key, {streak, link.confidence, std::string(fingerprint)});
    }
    return next;
}

StateResult load_stability(std::string_view repo_root) noexcept {
    try {
        const auto file = link_stability_path(repo_root);
        if (file.contains('\0'))
            return Unexpected(SpecDiagnostic{SpecError::ReadFailed, "invalid stability path"});
        const auto path = from_utf8(file);
        const auto data = lapilli::fs::read_file(path, 0x1fffffe8);
        if (data.status == ReadStatus::missing) {
            // Lapilli also reports ENOTDIR as missing. Node starts empty only on ENOENT.
            std::error_code error;
            const auto status = std::filesystem::status(path, error);
            if (error == std::errc::no_such_file_or_directory ||
                (!error && status.type() == std::filesystem::file_type::not_found))
                return LinkStabilityState{};
            if (error)
                return Unexpected(
                    SpecDiagnostic{SpecError::ReadFailed, file + ": " + error.message()});
        }
        if (data.status != ReadStatus::ok)
            return Unexpected(SpecDiagnostic{SpecError::ReadFailed, data.error});
        return decode_stability(lapilli::json::parse(lapilli::text::sanitize_utf8(data.bytes)),
                                file);
    } catch (const lapilli::json::JsonError& error) {
        return Unexpected(SpecDiagnostic{SpecError::MalformedStability, error.what()});
    } catch (const std::exception& error) {
        return Unexpected(SpecDiagnostic{SpecError::ReadFailed, error.what()});
    }
}

Expected<std::string, SpecDiagnostic> save_stability(std::string_view repo_root,
                                                     const LinkStabilityState& state) {
    try {
        const auto file = link_stability_path(repo_root);
        if (file.contains('\0'))
            return Unexpected(SpecDiagnostic{SpecError::WriteFailed, "invalid stability path"});
        auto entries = Json::object();
        for (const auto& [key, entry] : state) {
            entries[key] = Json{{"streak", entry.streak},
                                {"lastConfidence", entry.last_confidence},
                                {"lastFingerprint", entry.last_fingerprint}};
        }
        const Json doc = {{"version", 1}, {"entries", std::move(entries)}};
        lapilli::fs::write_file(from_utf8(file), lapilli::json::stringify(doc, 2) + "\n");
        return file;
    } catch (const std::exception& error) {
        return Unexpected(SpecDiagnostic{SpecError::WriteFailed, error.what()});
    }
}

StateResult record_analysis(std::string_view repo_root, std::span<const Link> links,
                            std::string_view fingerprint) {
    const auto prior = load_stability(repo_root);
    if (!prior) return Unexpected(prior.error());
    auto next = update_stability(*prior, links, fingerprint);
    const auto saved = save_stability(repo_root, next);
    if (!saved) return Unexpected(saved.error());
    return next;
}
} // namespace anatomia::spec
