#pragma once

#include "domains/core/detect.hpp"
#include "spec/cache.hpp"

namespace anatomia::core::records {
// Cache payloads contain plain Node records. They never retain a live tree.
[[nodiscard]] Json encode(const FileNode& file);
[[nodiscard]] Json encode(const FunctionNode& function);
[[nodiscard]] Json encode(const std::vector<domains::DetectionResult>& detections);
[[nodiscard]] Json encode(const spec::SpecLinkResult& result);
// Untrusted entries with a missing field or invalid discriminant are cache misses.
[[nodiscard]] std::optional<FileNode> file(const Json& data);
[[nodiscard]] std::optional<std::vector<domains::DetectionResult>> detections(const Json& data);
[[nodiscard]] std::optional<spec::SpecLinkResult> spec_links(const Json& data);
} // namespace anatomia::core::records
