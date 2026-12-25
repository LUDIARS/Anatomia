#include "spec/explicit.hpp"

#include "spec/input.hpp"

#include <map>
namespace anatomia::spec {
namespace {
struct IndexView {
    std::span<const SpecClause> clauses;
    using Field = decltype(&SpecClause::id);
    Field member;
    std::map<std::string, std::vector<std::string>> cache{};
    void append_matches(std::vector<Link>& links, const std::string& file,
                        const std::string& needle) {
        auto [bucket, added] = cache.try_emplace(needle);
        if (added)
            for (const auto& clause : clauses)
                if ((clause.*member).contains(needle)) bucket->second.push_back(clause.id);
        for (const auto& id : bucket->second)
            links.push_back({{file}, id, 1, LinkEvidence::Explicit, {}});
    }
};
} // namespace
Expected<std::vector<Link>, SpecDiagnostic> find_explicit_links(
    std::span<const SpecClause> clauses, std::span<const std::string> code_files) noexcept {
    try {
        IndexView ids{clauses, &SpecClause::id};
        IndexView headings{clauses, &SpecClause::heading};
        IndexView texts{clauses, &SpecClause::text};
        std::vector<Link> links;
        for (const auto& file : code_files) {
            if (const auto source = input::read_source(file); source && !source->empty()) {
                input::each_capture(R"(@implements\s+(SPEC-\S+))", *source, [&](const auto& value) {
                    ids.append_matches(links, file, value);
                });
                input::each_capture(R"(@spec\s+(.+))", *source, [&](const auto& value) {
                    headings.append_matches(links, file, lapilli::text::js_trim(value));
                });
            }
            texts.append_matches(links, file, input::path::basename(file));
        }
        return links;
    } catch (const std::exception& error) {
        return Unexpected(SpecDiagnostic{SpecError::LinkFailed, error.what()});
    }
}
} // namespace anatomia::spec
