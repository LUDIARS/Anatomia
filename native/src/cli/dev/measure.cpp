#include "dag/measure.hpp"

#include "cli/dev/dev.hpp"
#include "cli/dev/perturb.hpp"
#include "cli/dev/sample.hpp"
#include "common/environment.hpp"
#include "common/json_records.hpp"
#include "core/analyze.hpp"
#include "core/bundle.hpp"
#include "core/verdict.hpp"
#include "spec/explicit.hpp"
#include "spec/parse.hpp"
#include "spec/structural.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <set>

namespace anatomia::cli::dev {
namespace {
using lapilli::Json;
using Strings = std::vector<std::string>;
constexpr std::size_t kExamples = 5;

// One hashed function together with the file it can be spliced back into.
struct Record {
    std::string name;
    std::string file;
    std::u16string definition;
    std::string hash;
    std::string body;
    std::shared_ptr<const std::u16string> source;
    std::size_t start = 0;
    std::size_t end = 0;
    std::size_t occurrence = 0;
};
struct Corpus {
    std::size_t files = 0;
    std::size_t parsed = 0;
    std::size_t skipped = 0;
    std::vector<Record> records;
};

// The offset of a position, counting line feeds only, as posToOffset() does.
std::size_t offset_of(std::u16string_view source, const SourcePosition& position) {
    std::size_t offset = 0;
    for (std::size_t line = 0; line < position.line && offset < source.size(); ++offset)
        if (source[offset] == u'\n') ++line;
    return offset + position.column;
}

// The definition with CRLF turned into LF between its lines, as sliceDef() rebuilds it.
std::u16string definition_of(std::u16string_view source, std::size_t start, std::size_t end) {
    std::u16string text{source.substr(start, end - start)};
    std::size_t kept = 0;
    for (std::size_t i = 0; i < text.size(); ++i)
        if (text[i] != u'\r' || i + 1 == text.size() || text[i + 1] != u'\n')
            text[kept++] = text[i];
    text.resize(kept);
    return text;
}

void collect_records(Corpus& corpus, const std::string& file) {
    const auto bytes = read_source(file);
    const auto functions =
        bytes ? ranked_functions(*bytes, Lang::Cpp, file) : Unexpected{bytes.error()};
    if (!functions) {
        ++corpus.skipped;
        return;
    }
    ++corpus.parsed;
    const auto source = std::make_shared<const std::u16string>(lapilli::text::to_utf16(*bytes));
    for (const auto& [fn, occurrence, normalized] : *functions) {
        const auto start = offset_of(*source, fn.source_range.start);
        const auto end = offset_of(*source, fn.source_range.end);
        corpus.records.push_back({fn.name, file, definition_of(*source, start, end), fn.id->value,
                                  fn.body_ast->text, source, start, end, occurrence});
    }
}

// Hash the same function after an edit. Keep the whole file, since its scopes are in the hash.
std::optional<std::string> rehash(const Record& record, std::u16string_view edited) {
    std::u16string full{std::u16string_view{*record.source}.substr(0, record.start)};
    full.append(edited);
    full.append(std::u16string_view{*record.source}.substr(record.end));
    const auto hash = dag::hash_named_snippet(lapilli::text::to_utf8(full), Lang::Cpp, record.name,
                                              record.file, record.occurrence);
    return hash ? *hash : std::nullopt;
}
std::string example(const Record& record) {
    return path::basename(record.file) + ":" + record.name;
}

using Transform = std::optional<std::u16string> (*)(const std::u16string&);
Json same_meaning(std::string_view name, std::span<const Record> records, Transform transform,
                  bool (*artifact)(const std::u16string&) = nullptr) {
    std::size_t ok = 0;
    std::size_t bad = 0;
    std::size_t artifacts = 0;
    std::size_t skipped = 0;
    Strings examples;
    for (const auto& record : records) {
        const auto edited = transform(record.definition);
        const auto hash = edited ? rehash(record, *edited) : std::nullopt;
        if (!hash)
            ++skipped;
        else if (*hash == record.hash)
            ++ok;
        else {
            ++bad;
            if (artifact && artifact(record.definition))
                ++artifacts;
            else if (examples.size() < kExamples)
                examples.push_back(example(record));
        }
    }
    return {{"name", name},
            {"ok", ok},
            {"bad", bad},
            {"badArtifact", artifacts},
            {"badReal", bad - artifacts},
            {"skip", skipped},
            {"examples", examples}};
}

Json mutated(std::string_view name, std::span<const Record> records, Transform transform) {
    std::size_t detected = 0;
    std::size_t missed = 0;
    std::size_t skipped = 0;
    Strings examples;
    for (const auto& record : records) {
        const auto edited = transform(record.definition);
        const auto hash =
            edited && *edited != record.definition ? rehash(record, *edited) : std::nullopt;
        if (!hash)
            ++skipped;
        else if (*hash != record.hash)
            ++detected;
        else {
            ++missed;
            if (examples.size() < kExamples) examples.push_back(example(record));
        }
    }
    return {{"name", name},
            {"detected", detected},
            {"missed", missed},
            {"skip", skipped},
            {"examples", examples}};
}

Json stability(std::span<const Record> records) {
    std::size_t ok = 0;
    for (const auto& record : records) {
        const auto hash =
            unwrap(dag::hash_named_snippet(lapilli::text::to_utf8(*record.source), Lang::Cpp,
                                           record.name, record.file, record.occurrence));
        if (hash && *hash == record.hash) ++ok;
    }
    return {{"ok", ok}, {"total", records.size()}};
}

// Two different bodies under one hash are a collision.
Json collisions(std::span<const Record> records) {
    lapilli::OrderedMap<std::string, std::vector<const Record*>> by_hash;
    std::set<std::string> distinct;
    for (const auto& record : records) {
        if (!by_hash.has(record.hash)) by_hash.set(record.hash, {});
        by_hash.get(record.hash)->push_back(&record);
        distinct.insert(collapse_spaces(record.body));
    }
    double colliding = 0;
    auto groups = Json::array();
    for (const auto& [hash, group] : by_hash) {
        std::set<std::string> bodies;
        Strings members;
        for (const auto* record : group) {
            bodies.insert(collapse_spaces(record->body));
            members.push_back(record->name + "@" + path::basename(record->file));
        }
        if (bodies.size() < 2) continue;
        colliding += pairs(bodies.size());
        groups.push_back({{"hash", hash}, {"members", members}, {"distinctBodies", bodies.size()}});
    }
    const auto total = pairs(distinct.size());
    const auto count = groups.size();
    return {{"hashBuckets", by_hash.size()}, {"distinctBodies", distinct.size()},
            {"collisionGroups", count},      {"collidingDistinctPairs", colliding},
            {"totalDistinctPairs", total},   {"falseCollisionRate", ratio(colliding, total)},
            {"examples", std::move(groups)}};
}

// Sum the analysis of each root. The last context serves the bundle and the verdict.
struct Aggregate {
    std::size_t functions = 0;
    std::size_t nodes = 0;
    std::size_t edges = 0;
    std::size_t clauses = 0;
    std::size_t links = 0;
    std::size_t skipped = 0;
    struct Domain {
        std::size_t implementors = 0;
        std::size_t violations = 0;
    };
    lapilli::OrderedMap<std::string, Domain> domains{};

    void add(const core::AnalysisContext& context) {
        functions += context.functions.size();
        nodes += context.graph.all_nodes().size();
        edges += count_edges(context);
        if (context.spec_clauses) clauses += context.spec_clauses->size();
        if (context.links) links += context.links->size();
        if (context.skipped) skipped += context.skipped->size();
        if (!context.domains) return;
        for (const auto& found : *context.domains) {
            auto sum = domains.get_copy(found.domain).value_or(Domain{});
            sum.implementors += found.implementors.size();
            sum.violations += found.violations.size();
            domains.set(found.domain, sum);
        }
    }
    [[nodiscard]] Json encode() const {
        auto rows = Json::array();
        for (const auto& [name, sum] : domains)
            rows.push_back({{"domain", name},
                            {"implementors", sum.implementors},
                            {"violations", sum.violations}});
        return {{"functions", functions},    {"graphNodes", nodes}, {"graphEdges", edges},
                {"specClauses", clauses},    {"links", links},      {"skipped", skipped},
                {"domains", std::move(rows)}};
    }
};

// The roots of a subset hold no specification, so link its files to the one of the repository.
Json spec_linking(std::span<const Record> records, const std::string& directory) {
    constexpr std::array<std::string_view, 1> kMarkdown{".md"};
    const auto files = list_files(directory, kMarkdown);
    if (files.empty()) return {{"note", "no spec dir at " + directory}};
    lapilli::OrderedSet<std::string> unique;
    for (const auto& record : records) unique.add(record.file);
    const Strings code(unique.begin(), unique.end());
    try {
        const auto clauses = unwrap(spec::parse_spec_files(files));
        const auto stated = unwrap(spec::find_explicit_links(clauses, code));
        const auto structural = unwrap(spec::find_structural_links(clauses, code));
        return {{"specFiles", files.size()},
                {"clauses", clauses.size()},
                {"codeFiles", code.size()},
                {"explicitLinks", stated.size()},
                {"structuralLinks", structural.size()}};
    } catch (const Failure& failure) {
        return {{"error", failure.message}};
    }
}

std::string bundle_text(const core::AnalysisContext& context) {
    core::BundleRequest request;
    request.task = "add a new combat action with knockback";
    return lapilli::json::stringify(
        records::encode(unwrap(core::build_context_bundle(context, request))));
}

constexpr std::string_view kSyntheticChange = R"(
      void applyKnockback(float impulse, float dir[3]) {
        float v = impulse;
        for (int i = 0; i < 3; ++i) dir[i] *= v;
      }
    )";

Result measure(const Strings& roots, const std::string& spec_directory) {
    constexpr std::array<std::string_view, 2> kSources{".cpp", ".h"};
    Corpus corpus;
    for (const auto& root : roots) {
        const auto files = list_files(root, kSources);
        corpus.files += files.size();
        for (const auto& file : files) collect_records(corpus, file);
    }
    const auto& records = corpus.records;
    Json out{{"coverage",
              {{"filesTotal", corpus.files},
               {"parsed", corpus.parsed},
               {"skipped", corpus.skipped},
               {"functions", records.size()}}}};
    out["stability"] = stability(records);
    out["sameMeaning"] = Json::array(
        {same_meaning("reformat-whitespace", records, perturb::reformat, perturb::has_wide_string),
         same_meaning("insert-comments", records, perturb::insert_comment),
         same_meaning("rename-locals", records, perturb::rename_local)});
    out["mutations"] =
        Json::array({mutated("add-statement-in-body", records, perturb::add_statement)});
    out["collisions"] = collisions(records);
    Aggregate aggregate;
    std::optional<core::AnalysisContext> last;
    for (const auto& root : roots) {
        last = analyze_quietly(root);
        aggregate.add(*last);
    }
    out["analyzeAggregate"] = aggregate.encode();
    out["specLinking"] = spec_linking(records, spec_directory);
    if (last) {
        const auto first = bundle_text(*last);
        out["bundleDeterminism"] = {{"identical", first == bundle_text(*last)}};
        out["verify"] = verdict_summary(unwrap(core::build_verdict(*last, kSyntheticChange)));
    }
    return Output{.output = lapilli::json::stringify(out, 2)};
}
} // namespace

Result cmd_measure(Arguments args) {
    const auto repo = anatomia::read_environment_variable("ANATOMIA_SPEC_REPO");
    const std::string spec = repo && !repo->empty() ? *repo : "E:/Document/Ars/AdventureCube";
    Strings roots(args.begin(), args.end());
    if (roots.empty())
        roots = {"E:/Document/Ars/AdventureCube/src/combat",
                 "E:/Document/Ars/AdventureCube/src/skill",
                 "E:/Document/Ars/AdventureCube/src/equipment"};
    return guarded([&] { return measure(roots, spec + "/spec"); });
}

} // namespace anatomia::cli::dev
