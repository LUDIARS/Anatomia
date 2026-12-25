#include "domains/retune/error.hpp"

namespace anatomia::domains::retune {

std::string_view to_string(RetuneError code) noexcept {
    switch (code) {
        case RetuneError::InvalidTaxonomy: return "invalid taxonomy";
        case RetuneError::Analysis: return "analysis";
        case RetuneError::Provider: return "provider";
        case RetuneError::InvalidJson: return "invalid JSON";
        case RetuneError::FileSystem: return "file system";
    }
    return "unknown retune error";
}

} // namespace anatomia::domains::retune
