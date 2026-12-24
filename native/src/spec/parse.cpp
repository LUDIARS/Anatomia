#include "spec/parse.hpp"

#include "knowledge/base/okf_parser.hpp"
#include "spec/input.hpp"

#include <iostream>
#include <iterator>
namespace anatomia::spec {
namespace {
using Clauses = Expected<std::vector<SpecClause>, knowledge::OkfDiagnostic>;
Clauses extract_clauses(Expected<knowledge::ParsedOkfDocument, knowledge::OkfDiagnostic> doc) {
    if (!doc) return Unexpected(doc.error());
    return std::move(doc->clauses);
}
std::string replace_all(std::string_view input, std::string_view pattern,
                        std::string_view replacement) {
    auto regex = input::checked_regex(js::Regex::compile(pattern, "g"));
    return lapilli::text::to_utf8(input::checked_regex(regex.replace(input, replacement)));
}
} // namespace
std::string slugify(std::string_view text) {
    const auto cleaned =
        lapilli::text::js_trim(replace_all(input::lower_case(text), R"([^\w\s-])", ""));
    return replace_all(replace_all(cleaned, R"([\s_]+)", "-"), "-+", "-");
}
Clauses parse_md_file(std::string_view file_path, std::optional<std::string_view> source_file,
                      const knowledge::OkfParserOptions& options) noexcept {
    auto settings = options;
    settings.source_file = source_file;
    return extract_clauses(knowledge::parse_okf_file(file_path, settings));
}
Clauses parse_md_text(std::string_view content, std::string_view source_file,
                      const knowledge::OkfParserOptions& options) noexcept {
    auto settings = options;
    settings.source_file = source_file;
    return extract_clauses(knowledge::parse_okf_content(content, source_file, settings));
}
Clauses parse_spec_files(std::span<const std::string> paths,
                         const knowledge::OkfParserOptions& options) noexcept {
    std::vector<SpecClause> result;
    for (const auto& file : paths) {
        auto parsed = parse_md_file(file, std::nullopt, options);
        if (!parsed) {
            std::cerr << "[anatomia/spec] skipped " << file << ": " << parsed.error().message
                      << '\n';
            continue;
        }
        result.insert(result.end(), std::make_move_iterator(parsed->begin()),
                      std::make_move_iterator(parsed->end()));
    }
    return result;
}
} // namespace anatomia::spec
