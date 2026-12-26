#include "inspection.hpp"
#include "project/fingerprint.hpp"

#include <array>
#include <stdexcept>

namespace anatomia::knowledge::detail {
// Both projections omit generated data while retaining the project's source and Unity settings.
std::string projection_source_stamp(std::string_view root, std::string_view write_root) {
    project::Fingerprints fingerprints;
    const std::array excluded{artifact_path(write_root, "data")};
    auto stamp = fingerprints.compute_fingerprint(root, {}, excluded);
    if (!stamp) throw std::runtime_error(stamp.error().message);
    return std::move(*stamp);
}
} // namespace anatomia::knowledge::detail
