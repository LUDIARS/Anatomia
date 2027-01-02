#include "inspection.hpp"
#include "project/fingerprint.hpp"
#include "project/paths.hpp"

#include <lapilli/fs.hpp>

#include <array>
#include <filesystem>
#include <stdexcept>
#include <utility>

namespace anatomia::knowledge::detail {
// Both projections omit generated data while retaining the project's source and Unity settings.
std::string projection_source_stamp(std::string_view root, std::string_view write_root) {
    project::Fingerprints fingerprints;
    auto data = artifact_path(write_root, "data");
#ifdef _WIN32
    // canonical() expands Windows short names, but the source walk and its
    // fingerprint retain the registered spelling. Rebase only the exclusion.
    const auto canonical_root =
        lapilli::fs::to_utf8(std::filesystem::canonical(lapilli::fs::from_utf8(root)));
    const auto suffix = project::path::relative(canonical_root, data);
    if (!suffix) throw std::runtime_error(std::string(node_path::to_string(suffix.error())));
    if (!suffix->starts_with("..") && !project::path::is_absolute(*suffix))
        data = project::path::join(root, *suffix);
#endif
    const std::array excluded{std::move(data)};
    auto stamp = fingerprints.compute_fingerprint(root, {}, excluded);
    if (!stamp) throw std::runtime_error(stamp.error().message);
    return std::move(*stamp);
}
} // namespace anatomia::knowledge::detail
