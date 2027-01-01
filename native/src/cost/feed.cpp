#include "cost/feed.hpp"

#include "common/environment.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/lines.hpp>
#include <lapilli/text.hpp>

#include <fstream>
#include <utility>

namespace anatomia::cost {
namespace {
// get_cost_feed resolves the process environment only once. Resetting the
// default does not invalidate handles held by an active request.
// ANATOMIA_ALLOW_GLOBAL: serialize changes to the process cost-log destination.
obs::Mutex default_mutex;
// ANATOMIA_ALLOW_GLOBAL: the process-wide ANATOMIA_COST_LOG sink, shared across requests.
__attribute__((guarded_by(default_mutex))) std::shared_ptr<CostFeed> default_feed;
} // namespace

CostFeed::CostFeed(std::filesystem::path path) : path_(std::move(path)) {}

void CostFeed::record(CostFeedEntry entry) {
    obs::LockGuard lock(mutex_);
    if (!path_) {
        entries_.push_back(std::move(entry));
        return;
    }
    // Serialize appends under the same lock. A missing parent directory must
    // neither be created nor fail an otherwise successful ingestion.
    try {
        lapilli::fs::append_file(*path_, lapilli::json::stringify(entry) + "\n", false);
    } catch (const lapilli::fs::FsError&) {
        return;
    }
}

std::vector<CostFeedEntry> CostFeed::read() const {
    obs::LockGuard lock(mutex_);
    return path_ ? read_cost_entries(*path_) : entries_;
}

void CostFeed::flush() const {
    // record closes each append before unlocking. Taking the lock is a barrier.
    obs::LockGuard lock(mutex_);
}

std::vector<CostFeedEntry> read_cost_entries(const std::filesystem::path& path) noexcept {
    try {
        std::ifstream input(path, std::ios::binary);
        if (!input) return {};
        lapilli::lines::LineReader reader(input,
                                          {.overflow = lapilli::lines::Overflow::discard,
                                           .terminators = lapilli::lines::Terminators::lf_crlf});
        std::vector<CostFeedEntry> entries;
        while (const auto line = reader.next()) {
            const auto text = lapilli::text::js_trim(line->text);
            if (text.empty()) continue;
            auto row = lapilli::json::try_parse(text);
            if (row && row->contains("service") && row->at("service").is_string() &&
                row->contains("sessionId") && row->at("sessionId").is_string()) {
                entries.push_back(std::move(*row));
            }
        }
        if (input.bad()) return {};
        return entries;
    } catch (...) {
        // As with a missing file, a failed read yields no partial snapshot.
        return {};
    }
}

std::shared_ptr<CostFeed> create_memory_cost_feed() { return std::make_shared<CostFeed>(); }

std::shared_ptr<CostFeed> create_jsonl_cost_feed(std::filesystem::path path) {
    return std::make_shared<CostFeed>(std::move(path));
}

std::shared_ptr<CostFeed> get_cost_feed() {
    obs::LockGuard lock(default_mutex);
    if (!default_feed) {
        const auto configured = anatomia::read_environment_variable("ANATOMIA_COST_LOG");
        const auto path = lapilli::text::js_trim(configured.value_or(""));
        default_feed = path.empty() ? create_memory_cost_feed()
                                    : create_jsonl_cost_feed(lapilli::fs::from_utf8(path));
    }
    return default_feed;
}

void reset_cost_feed() {
    obs::LockGuard lock(default_mutex);
    default_feed.reset();
}
} // namespace anatomia::cost
