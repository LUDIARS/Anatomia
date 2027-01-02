#pragma once

#include <lapilli/http/server.hpp>
#include <lapilli/json.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace anatomia::web {

// HTTP supplies only the five completed-call fields to the writer.
using RequestRecorder = std::function<void(const lapilli::Json&)>;
// Normalize the explicit caller label, without inferring identity from other headers.
[[nodiscard]] std::string caller_label(std::string_view value);
// Validate the requested UTC dates and read the retained completion records.
[[nodiscard]] lapilli::http::ServerResponse request_usage_report(
    const lapilli::http::ServerRequest& request);
// Append completed calls to daily Vestigium JSONL files under logs_directory.
[[nodiscard]] RequestRecorder request_recorder(std::filesystem::path logs_directory);
// Send a route template and a measured result to the optional recorder.
void record_request(const RequestRecorder& record, std::string_view method, std::string_view route,
                    std::string_view caller, int status, double duration_ms) noexcept;

} // namespace anatomia::web
