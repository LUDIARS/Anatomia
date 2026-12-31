// @spec feature: context 供給（ContextBundle / landing / impact）
#include "supply/error.hpp"

namespace anatomia::supply {
std::string to_string(SupplyError error) {
    switch (error) {
        case SupplyError::Input: return "invalid input";
        case SupplyError::Graph: return "graph query failed";
        case SupplyError::Cache: return "cache failed";
        case SupplyError::Digest: return "digest failed";
        case SupplyError::Embedding: return "embedding failed";
        case SupplyError::Plan: return "plan failed";
        case SupplyError::Io: return "file access failed";
        case SupplyError::Provider: return "provider failed";
        case SupplyError::Analysis: return "analysis failed";
    }
    return {};
}
} // namespace anatomia::supply
