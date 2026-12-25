// @spec Source reference evidence
// @spec 増分の仕組み（2 段）
#include "project/file_cache.hpp"

#include "common/js/gzip.hpp"
#include "core/records.hpp"
#include "dag/hash.hpp"
#include "project/paths.hpp"

#include <lapilli/fs.hpp>

#include <algorithm>

namespace anatomia::core {
namespace {
constexpr int kVersion = 6;
constexpr std::size_t kMaxCompressed = 64U << 20;
constexpr std::size_t kMaxExpanded = 256U << 20;

Expected<std::filesystem::path, std::string> location(std::string_view directory,
                                                      std::string_view path,
                                                      std::string_view hash) {
    auto key = dag::sha256_hex(std::to_string(kVersion) + '\0' +
                               project::slashes(std::string{path}) + '\0' + std::string{hash});
    if (!key) return Unexpected{std::string{"cache key digest failed"}};
    return lapilli::fs::from_utf8(directory) / key->substr(0, 2) / (*key + ".json.gz");
}

bool valid_scopes(const SourceReferenceSyntax& syntax) {
    for (std::size_t i = 0; i < syntax.scopes.size(); ++i) {
        const auto& parent = syntax.scopes[i].parent;
        if (parent && *parent >= i) return false;
    }
    const auto valid = [&](const auto& item) { return syntax.scopes.size() > item.scope; };
    return std::ranges::all_of(syntax.bindings, valid) &&
           std::ranges::all_of(syntax.references, valid);
}

bool valid_record(const FileNode& file, std::string_view path, std::string_view hash) {
    if (file.path != path || file.content_hash != hash) return false;
    if (file.reference_syntax && !valid_scopes(*file.reference_syntax)) return false;
    return std::ranges::all_of(file.functions, [&](const auto& fn) {
        const auto* facts = std::get_if<FunctionEdgeInfo>(&fn.edge_info);
        if (!fn.id || !facts || facts->anchor_id != *fn.id || fn.source_range.file_path != path)
            return false;
        return !file.template_keys ||
               (fn.template_matches &&
                std::ranges::all_of(*file.template_keys, [&](const auto& key) {
                    return fn.template_matches->has(key);
                }));
    });
}
} // namespace

std::optional<FileNode> FileAnalysisCache::get(std::string_view path, std::string_view hash) const {
    const auto entry = location(directory_, path, hash);
    if (!entry) return std::nullopt;
    const auto input = lapilli::fs::read_file(*entry, kMaxCompressed);
    if (input.status != lapilli::fs::ReadStatus::ok) return std::nullopt;
    auto bytes = js::gunzip(input.bytes, kMaxExpanded);
    if (!bytes) return std::nullopt;
    try {
        const auto data =
            lapilli::json::parse(*bytes, {.max_bytes = kMaxExpanded, .max_elements = kMaxExpanded});
        if (!data.is_object() || !data.contains("version") || data.at("version") != kVersion ||
            !data.contains("file"))
            return std::nullopt;
        auto file = records::file(data.at("file"));
        if (!file || !valid_record(*file, path, hash)) return std::nullopt;
        return file;
    } catch (const lapilli::json::JsonError&) {
        return std::nullopt;
    }
}

Expected<bool, std::string> FileAnalysisCache::set(std::string_view path, std::string_view hash,
                                                   const FileNode& file) const {
    const auto entry = location(directory_, path, hash);
    if (!entry) return Unexpected{entry.error()};
    try {
        const auto bytes =
            lapilli::json::stringify({{"version", kVersion}, {"file", records::encode(file)}});
        auto zipped = js::gzip(bytes);
        if (!zipped) return Unexpected{std::string{js::to_string(zipped.error())}};
        lapilli::fs::write_file_atomic(*entry, *zipped);
        return true;
    } catch (const lapilli::fs::FsError& e) {
        return Unexpected{std::string{e.what()}};
    } catch (const lapilli::json::JsonError& e) {
        return Unexpected{std::string{e.what()}};
    } catch (const Json::exception& e) {
        return Unexpected{std::string{e.what()}};
    }
}
} // namespace anatomia::core
