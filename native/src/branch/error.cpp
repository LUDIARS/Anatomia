#include "branch/error.hpp"

namespace anatomia::branch {
std::string to_string(BranchError error) {
    switch (error) {
        case BranchError::Process: return "Process";
        case BranchError::Input: return "Input";
        case BranchError::Parse: return "Parse";
        case BranchError::Analysis: return "Analysis";
    }
    return "UnknownBranchError";
}
} // namespace anatomia::branch
