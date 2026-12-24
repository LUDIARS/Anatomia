#include "knowledge/base/okf_parser.hpp"

#include <lapilli/text.hpp>

#include <bit>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>
namespace {
bool valid(const anatomia::SpecClause& clause, const anatomia::knowledge::ParsedOkfDocument& doc) {
    if (clause.document_id != doc.document_id || !clause.provenance || !clause.source_lines)
        return false;
    const auto range = *clause.source_lines;
    return clause.provenance->source_revision == doc.source_revision && range.start != 0 &&
           range.end >= range.start;
}
// Routed documents must not leak units into the authored specification.
void validate(const anatomia::knowledge::ParsedOkfDocument& doc) {
    if (doc.document_id.empty() || !doc.source_revision.starts_with("sha256:")) std::abort();
    if (doc.route != anatomia::knowledge::ParsedOkfDocument::Route::AuthoredSpec &&
        !doc.clauses.empty())
        std::abort();
    for (const auto& clause : doc.clauses) {
        if (!valid(clause, doc)) std::abort();
    }
}
} // namespace
// An unsupported opted-in type is a valid rejection. Internal decoder failures are crashes.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) noexcept {
    using namespace anatomia::knowledge;
    try {
        std::string raw;
        raw.reserve(size);
        for (auto byte : std::span(data, size)) raw += std::bit_cast<char>(byte);
        const auto result = parse_okf_content(lapilli::text::sanitize_utf8(raw), "fuzz.md");
        if (!result) {
            if (result.error().code != OkfError::InvalidType || result.error().message.empty())
                std::abort();
            return 0;
        }
        validate(*result);
        return 0;
    } catch (...) {
        std::abort();
    }
}
