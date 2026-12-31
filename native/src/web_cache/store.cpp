#include "web_cache/store.hpp"

#include "common/js/object.hpp"
#include "frameworks/scan_text.hpp"
#include "web_cache/files.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <filesystem>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace anatomia::web_cache {
namespace {
namespace path = frameworks::scan::path;

// Object views and the list whose length is their badge in the panel.
constexpr std::array<std::pair<std::string_view, std::string_view>, 9> kCountedLists{
    {{"scene-modules", "domains"},
     {"search-corpus", "entries"},
     {"domain-view", "views"},
     {"domain-map", "records"},
     {"business-domain-view", "domains"},
     {"program-domain-view", "layers"},
     {"scene-view", "scenes"},
     {"entrypoint-view", "entries"},
     {"graph", "nodes"}}};

const Json* member(const Json& row, std::string_view name) {
    if (!row.is_object()) return nullptr;
    const auto found = row.find(name);
    return found == row.end() ? nullptr : &*found;
}

// The prepared graph is an overview, so its badge is the size of the graph behind it.
Json overview_count(const Json& data) {
    const auto* schema = member(data, "schema");
    const auto* summary = member(data, "summary");
    if (schema == nullptr || summary == nullptr || *schema != "graph-overview-v1") return 0;
    const auto* count = member(*summary, "funcCount");
    return count != nullptr && count->is_number() ? *count : Json(0);
}

Json count_of(std::string_view view, const Json& data) {
    if (data.is_array()) return data.size();
    const auto* list = std::ranges::find(kCountedLists, view,
                                         &std::pair<std::string_view, std::string_view>::first);
    if (list == kCountedLists.end()) return 0;
    const auto* rows = member(data, list->second);
    if (rows != nullptr && rows->is_array()) return rows->size();
    return view == "graph" ? overview_count(data) : Json(0);
}

std::string envelope(std::string_view view, const PrepareStamp& stamp, const Json* data) {
    Json env = {{"version", kSchemaVersion},
                {"view", view},
                {"preparedAt", stamp.prepared_at},
                {"fingerprint", stamp.fingerprint}};
    if (data != nullptr) env["data"] = *data;
    js::order_keys(env);
    return lapilli::json::stringify(env);
}

// Cleanup never fails a run whose files are complete.
void discard(const std::string& directory) {
    std::error_code ignored;
    std::filesystem::remove_all(lapilli::fs::from_utf8(directory), ignored);
}

// Removes the staged directory on every way out.
class Staging {
public:
    explicit Staging(std::string directory) : directory_(std::move(directory)) {}
    Staging(const Staging&) = delete;
    Staging& operator=(const Staging&) = delete;
    Staging(Staging&&) = delete;
    Staging& operator=(Staging&&) = delete;
    ~Staging() { discard(directory_); }
    [[nodiscard]] const std::string& path() const noexcept { return directory_; }

private:
    std::string directory_;
};

void rotate(const std::string& staged, const std::string& active, const std::string& previous) {
    std::error_code error;
    const auto status = std::filesystem::symlink_status(lapilli::fs::from_utf8(active), error);
    const bool moved = std::filesystem::exists(status);
    if (moved) files::rename(active, previous);
    try {
        files::rename(staged, active);
    } catch (const std::runtime_error&) {
        if (moved) files::rename(previous, active);
        throw;
    }
    if (moved) discard(previous);
}

void write_slices(const std::string& directory, const PrepareStamp& stamp,
                  const GraphSlices& slices) {
    const auto active = path::join(directory, "graph-slices");
    const auto nonce = files::random_uuid();
    const Staging staged{active + ".tmp-" + nonce};
    for (const auto mode : {project::GraphViewMode::Function, project::GraphViewMode::Class}) {
        const auto target = path::join(staged.path(), mode_name(mode));
        files::make_directory(target);
        for (const auto& slice : slices.at(static_cast<std::size_t>(mode))) {
            const auto data = encode(slice);
            files::write_text(path::join(target, slice.key + ".json"),
                              envelope("graph", stamp, &data));
        }
    }
    rotate(staged.path(), active, active + ".old-" + nonce);
}

Json write_views(const std::string& directory, const PrepareStamp& stamp, const Json& bundle) {
    auto counts = Json::object();
    for (const auto view : kViews) {
        const auto* data = member(bundle, view);
        files::write_text(path::join(directory, std::string{view} + ".json"),
                          envelope(view, stamp, data));
        counts[view] = data != nullptr ? count_of(view, *data) : Json(0);
    }
    Json manifest = {{"version", kSchemaVersion},
                     {"projectId", stamp.project_id},
                     {"preparedAt", stamp.prepared_at},
                     {"fingerprint", stamp.fingerprint},
                     {"views", kViews},
                     {"counts", std::move(counts)}};
    files::write_text(path::join(directory, "manifest.json"),
                      lapilli::json::stringify(manifest, 2) + "\n");
    return manifest;
}

std::optional<Json> read_current(const std::string& file) {
    auto value = files::read_json(file);
    if (!value) return std::nullopt;
    const auto* version = member(*value, "version");
    if (version == nullptr || !version->is_number() || *version != kSchemaVersion)
        return std::nullopt;
    return std::move(*value);
}

bool is_slice_key(std::string_view key) {
    return key.size() == 16 && std::ranges::all_of(key, [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
           });
}
} // namespace

std::string web_dir(std::string_view project_cache_dir) {
    return path::join(project_cache_dir, "web");
}

CacheResult<Json> write_web_cache(std::string_view project_cache_dir, const PrepareStamp& stamp,
                                  const Json& bundle, const GraphSlices* slices) {
    try {
        const auto directory = web_dir(project_cache_dir);
        files::make_directory(directory);
        if (slices != nullptr) write_slices(directory, stamp, *slices);
        return write_views(directory, stamp, bundle);
    } catch (const std::exception& error) {
        return Unexpected{CacheError{error.what()}};
    }
}

std::optional<Json> read_web_manifest(std::string_view project_cache_dir) {
    return read_current(path::join(web_dir(project_cache_dir), "manifest.json"));
}

std::optional<Json> read_web_view(std::string_view project_cache_dir, std::string_view view) {
    // Only the fixed names reach the file system.
    if (std::ranges::find(kViews, view) == kViews.end()) return std::nullopt;
    return read_current(path::join(web_dir(project_cache_dir), std::string{view} + ".json"));
}

std::optional<Json> read_web_graph_slice(std::string_view project_cache_dir,
                                         project::GraphViewMode mode, std::string_view key) {
    if (!is_slice_key(key)) return std::nullopt;
    const auto directory =
        path::join(path::join(web_dir(project_cache_dir), "graph-slices"), mode_name(mode));
    return read_current(path::join(directory, lapilli::text::ascii_lower(key) + ".json"));
}

} // namespace anatomia::web_cache
