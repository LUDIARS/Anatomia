#include "spec/persist.hpp"

#include "common/js/object.hpp"
#include "spec/input.hpp"

#include <algorithm>
#include <array>
namespace anatomia::spec {
namespace {
constexpr std::array<std::string_view, 3> kEvidence{"explicit", "structural", "semantic"};
bool link_precedes(const Link& lhs, const Link& rhs) {
    const auto order = lhs.from == rhs.from ? js::locale_compare(lhs.to, rhs.to)
                                            : js::locale_compare(lhs.from.value, rhs.from.value);
    if (!order) throw std::runtime_error(std::string(js::to_string(order.error())));
    return *order < 0;
}
} // namespace
std::string spec_links_path(std::string_view repo_root) {
    return input::path::join(repo_root, kSpecLinksRel);
}
// A missing artifact is an empty initial state. Malformed content remains an error.
Expected<std::vector<Link>, SpecDiagnostic> load_ratified_links(
    std::string_view repo_root) noexcept {
    try {
        const auto file = spec_links_path(repo_root);
        const auto data = lapilli::fs::read_file(lapilli::fs::from_utf8(file), 0x1fffffe8);
        std::vector<Link> result;
        if (data.status == lapilli::fs::ReadStatus::missing) return result;
        if (data.status != lapilli::fs::ReadStatus::ok)
            return Unexpected(SpecDiagnostic{SpecError::ReadFailed, data.error});
        const auto doc = lapilli::json::parse(lapilli::text::sanitize_utf8(data.bytes));
        const auto malformed = Unexpected(SpecDiagnostic{
            SpecError::MalformedLinks, "spec-links: unsupported or malformed file at " + file});
        if (!doc.contains("version") || doc.at("version") != 1 || !doc.contains("links") ||
            !doc.at("links").is_array())
            return malformed;
        for (const auto& item : doc.at("links")) {
            const auto evidence =
                std::ranges::find(kEvidence, item.at("evidence").get<std::string>());
            if (evidence == kEvidence.end()) return malformed;
            Link link{{item.at("from").get<std::string>()},
                      item.at("to").get<std::string>(),
                      item.at("confidence").get<double>(),
                      static_cast<LinkEvidence>(evidence - kEvidence.begin()),
                      {}};
            if (item.contains("ratified")) link.ratified = item.at("ratified").get<bool>();
            result.push_back(std::move(link));
        }
        return result;
    } catch (const std::exception& error) {
        return Unexpected(SpecDiagnostic{SpecError::MalformedLinks, error.what()});
    }
}
Expected<std::string, SpecDiagnostic> save_ratified_links(std::string_view repo_root,
                                                          std::span<const Link> links) {
    try {
        std::vector<Link> approved;
        for (const auto& link : links)
            if (link.ratified.value_or(false)) approved.push_back(link);
        std::stable_sort(approved.begin(), approved.end(), link_precedes);
        auto rows = Json::array();
        for (const auto& link : approved)
            rows.push_back(Json{{"from", link.from.value},
                                {"to", link.to},
                                {"confidence", link.confidence},
                                {"evidence", kEvidence.at(static_cast<std::size_t>(link.evidence))},
                                {"ratified", true}});
        const Json doc = {{"version", 1}, {"links", std::move(rows)}};
        const auto file = spec_links_path(repo_root);
        lapilli::fs::write_file(lapilli::fs::from_utf8(file),
                                lapilli::json::stringify(doc, 2) + "\n");
        return file;
    } catch (const std::exception& error) {
        return Unexpected(SpecDiagnostic{SpecError::WriteFailed, error.what()});
    }
}
} // namespace anatomia::spec
