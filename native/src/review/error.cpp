#include "review/error.hpp"

namespace anatomia::review {
std::string to_string(ReviewError error) {
    switch (error) {
        case ReviewError::Input: return "Input";
        case ReviewError::Graph: return "Graph";
        case ReviewError::Analysis: return "Analysis";
        case ReviewError::Io: return "Io";
        case ReviewError::Digest: return "Digest";
        case ReviewError::Diff: return "Diff";
        case ReviewError::Verification: return "Verification";
    }
    return "UnknownReviewError";
}
} // namespace anatomia::review
