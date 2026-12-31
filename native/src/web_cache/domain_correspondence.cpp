#include "web_cache/domain_correspondence.hpp"

#include "frameworks/scan_text.hpp"
#include "knowledge/canonical_json.hpp"
#include "knowledge/domain_correspondence/derive.hpp"
#include "web_cache/files.hpp"
#include "web_cache/json.hpp"
#include "web_cache/store.hpp"

#include <exception>

namespace anatomia::web_cache {

CacheResult<knowledge::DomainCorrespondenceQuery> prepare_domain_correspondence(
    std::string_view project_cache_dir, const knowledge::KnowledgeGraph& state) {
    try {
        auto query = knowledge::derive_domain_correspondence(state);
        const auto text = knowledge::canonical_json(encode(query));
        if (!text) return Unexpected{CacheError{text.error().message}};
        const auto directory = web_dir(project_cache_dir);
        files::make_directory(directory);
        files::write_text(frameworks::scan::path::join(directory, "domain-correspondence.json"),
                          *text + "\n");
        return query;
    } catch (const std::exception& error) {
        return Unexpected{CacheError{error.what()}};
    }
}

} // namespace anatomia::web_cache
