#include "spec/semantic.hpp"

#include "spec/input.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
namespace anatomia::spec {
namespace {
double cosine_similarity(std::span<const double> lhs, std::span<const double> rhs) {
    double dot = 0;
    double a = 0;
    double b = 0;
    for (std::size_t i = 0; i < lhs.size(); ++i) {
        const auto y = i < rhs.size() ? rhs[i] : std::numeric_limits<double>::quiet_NaN();
        dot += lhs[i] * y;
        a += lhs[i] * lhs[i];
        b += y * y;
    }
    return a == 0 || b == 0 ? 0 : dot / (std::sqrt(a) * std::sqrt(b));
}
// Missing embeddings skip only their own pairs. Retain clause-major ordering.
void append_links(std::vector<Link>& links, std::span<const SpecClause> clauses,
                  std::span<const std::string> code_files,
                  std::span<const std::vector<double>> code, double threshold) {
    for (const auto& clause : clauses) {
        if (!clause.embedding) continue;
        for (std::size_t i = 0; i < std::min(code_files.size(), code.size()); ++i) {
            const double score = cosine_similarity(*clause.embedding, code[i]);
            if (score >= threshold)
                links.push_back({{code_files[i]}, clause.id, score, LinkEvidence::Semantic, {}});
        }
    }
}
} // namespace
Expected<std::vector<Link>, SpecDiagnostic> find_semantic_links(
    std::span<SpecClause> clauses, std::span<const std::string> code_files,
    const EmbeddingClient& embed_client, double threshold) {
    std::vector<Link> links;
    if (clauses.empty() || code_files.empty()) return links;
    std::vector<std::string> texts;
    for (const auto& clause : clauses) texts.push_back(clause.heading + " " + clause.text);
    auto vectors = embed_client(texts);
    if (!vectors) return Unexpected(vectors.error());
    for (std::size_t i = 0; i < clauses.size(); ++i) {
        if (i < vectors->size())
            clauses[i].embedding = std::move((*vectors)[i]);
        else
            clauses[i].embedding.reset();
    }
    std::vector<std::string> summaries;
    for (const auto& file : code_files) {
        auto name = input::path::basename(file);
        if (const auto source = input::read_source(file))
            name += " " + lapilli::text::js_slice(*source, 0, 200);
        summaries.push_back(std::move(name));
    }
    const auto code = embed_client(summaries);
    if (!code) return Unexpected(code.error());
    append_links(links, clauses, code_files, *code, threshold);
    return links;
}
} // namespace anatomia::spec
