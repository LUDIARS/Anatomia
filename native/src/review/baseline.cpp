// @spec feature: 決定的コード構造レビュー
#include "review/baseline.hpp"

#include <lapilli/budget.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <optional>
#include <system_error>
#include <utility>

namespace anatomia::review {
namespace {
using Fingerprints = lapilli::OrderedSet<std::string>;

// `new Set(value ?? [])`. Values which are no strings never equal a fingerprint.
Expected<Fingerprints, std::string> fingerprints(const Json& file, std::string_view key) {
    Fingerprints result;
    const auto found = file.is_object() ? file.find(key) : file.end();
    if (!file.is_object() || found == file.end() || found->is_null()) return result;
    if (found->is_string()) {
        // A string iterates by code point.
        const auto units = lapilli::text::to_utf16(found->get_ref<const std::string&>());
        for (std::size_t i = 0; i < units.size(); ++i) {
            const auto lead = units.at(i) >= 0xd800 && units.at(i) <= 0xdbff;
            const std::size_t width = lead && i + 1 < units.size() ? 2 : 1;
            result.add(lapilli::text::to_utf8(std::u16string_view{units}.substr(i, width)));
            i += width - 1;
        }
        return result;
    }
    if (!found->is_array()) {
        std::string subject = "object";
        if (found->is_number()) subject = "number " + lapilli::json::stringify(*found);
        if (found->is_boolean()) subject = found->get<bool>() ? "boolean true" : "boolean false";
        return Unexpected{subject +
                          " is not iterable (cannot read property Symbol(Symbol.iterator))"};
    }
    for (const auto& item : *found)
        if (item.is_string()) result.add(item.get<std::string>());
    return result;
}

std::optional<Json> read_json(std::string_view path) {
    const auto input = lapilli::fs::read_file(lapilli::fs::from_utf8(path), lapilli::unlimited);
    // JSON.parse refuses a byte order mark, which readFile() keeps.
    if (input.status != lapilli::fs::ReadStatus::ok || input.bytes.starts_with("\xEF\xBB\xBF"))
        return std::nullopt;
    return lapilli::json::try_parse(
        lapilli::text::sanitize_utf8(input.bytes),
        {.max_bytes = lapilli::unlimited, .max_elements = lapilli::unlimited});
}

// The message of the exception that writeFile() rejects with.
std::string open_failure(int code, std::string_view path) {
    struct Known {
        int code;
        std::string_view text;
    };
    constexpr std::array kKnown{Known{ENOENT, "ENOENT: no such file or directory"},
                                Known{EISDIR, "EISDIR: illegal operation on a directory"},
                                Known{ENOTDIR, "ENOTDIR: not a directory"},
                                Known{EACCES, "EACCES: permission denied"},
                                Known{EPERM, "EPERM: operation not permitted"},
                                Known{EROFS, "EROFS: read-only file system"}};
    const auto found = std::ranges::find(kKnown, code, &Known::code);
    const auto text = found == kKnown.end() ? std::string_view{"EIO: i/o error"} : found->text;
    return std::string{text} + ", open '" + std::string{path} + "'";
}

template <class T, class Fingerprint>
void drop_known(std::vector<T>& findings, const Fingerprints& known, Fingerprint fingerprint) {
    std::erase_if(findings, [&](const T& finding) { return known.has(fingerprint(finding)); });
}

template <class T, class Fingerprint>
std::vector<std::string> collect(const std::vector<T>& findings, Fingerprint fingerprint) {
    std::vector<std::string> result;
    result.reserve(findings.size());
    for (const auto& finding : findings) result.push_back(fingerprint(finding));
    return result;
}
} // namespace

std::string fingerprint_violation(const ReviewViolation& violation) {
    return violation.rule + '\0' + violation.evidence;
}

std::string fingerprint_dup(const ReviewDup& dup) { return dup.anchor.value; }

std::string fingerprint_cycle(std::span<const ReviewLocation> cycle) {
    std::string result;
    for (const auto& location : cycle) {
        if (&location != &cycle.front()) result += ',';
        result += location.file + ":" + std::to_string(location.line);
    }
    return result;
}

std::string fingerprint_coupling(const ReviewDomainCoupling& coupling) {
    return coupling.from + "→" + coupling.to;
}

ReviewResult<ReviewBaseline> load_baseline(std::string_view path) {
    ReviewBaseline baseline;
    const auto file = read_json(path);
    if (!file) return baseline;
    if (file->is_null())
        return Unexpected{ReviewFailure{ReviewError::Input,
                                        "Cannot read properties of null (reading 'violations')"}};
    struct Field {
        std::string_view key;
        Fingerprints ReviewBaseline::*member;
    };
    constexpr std::array kFields{Field{"violations", &ReviewBaseline::violations},
                                 Field{"structuralDup", &ReviewBaseline::structural_dup},
                                 Field{"cycles", &ReviewBaseline::cycles},
                                 Field{"domainCoupling", &ReviewBaseline::domain_coupling}};
    for (const auto& field : kFields) {
        auto known = fingerprints(*file, field.key);
        if (!known) return Unexpected{ReviewFailure{ReviewError::Input, known.error()}};
        baseline.*field.member = std::move(*known);
    }
    return baseline;
}

ReviewResult<std::monostate> save_baseline(std::string_view path, const ReviewReport& report) {
    const Json file{{"violations", collect(report.violations, fingerprint_violation)},
                    {"structuralDup", collect(report.structural_dup, fingerprint_dup)},
                    {"cycles", collect(report.cycles, fingerprint_cycle)},
                    {"domainCoupling", collect(report.domain_coupling, fingerprint_coupling)}};
    const auto target = lapilli::fs::from_utf8(path);
    errno = 0;
    std::ofstream output(target, std::ios::binary | std::ios::trunc);
    if (!output) {
        auto code = errno;
#ifdef _WIN32
        // The CRT uses EACCES for a directory. libuv reports EISDIR for writeFile.
        std::error_code error;
        if (code == EACCES && std::filesystem::is_directory(target, error)) code = EISDIR;
#endif
        return Unexpected{ReviewFailure{ReviewError::Io, open_failure(code, path)}};
    }
    output << lapilli::json::stringify(file, 2) << '\n';
    output.close();
    if (!output) return Unexpected{ReviewFailure{ReviewError::Io, open_failure(errno, path)}};
    return std::monostate{};
}

ReviewReport apply_baseline(const ReviewReport& report, const ReviewBaseline& baseline) {
    auto result = report;
    drop_known(result.violations, baseline.violations, fingerprint_violation);
    drop_known(result.structural_dup, baseline.structural_dup, fingerprint_dup);
    drop_known(result.cycles, baseline.cycles, fingerprint_cycle);
    drop_known(result.domain_coupling, baseline.domain_coupling, fingerprint_coupling);
    result.summary.violations = result.violations.size();
    result.summary.structural_dup = result.structural_dup.size();
    result.summary.cycles = result.cycles.size();
    result.summary.domain_coupling = result.domain_coupling.size();
    return result;
}
} // namespace anatomia::review
