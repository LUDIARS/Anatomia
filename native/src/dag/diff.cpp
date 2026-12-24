// Domain: static-anatomy
#include "diff.hpp"

#include <string>
#include <unordered_map>
#include <unordered_set>

namespace anatomia::dag {
namespace {
std::string key_of(const FunctionNode& fn) { return fn.name + " " + fn.signature; }
} // namespace

DiffResult diff_files(const FileNode& before, const FileNode& after) {
    // Lookup only. Node's Map keeps the last occurrence, output follows each source vector.
    std::unordered_map<std::string, const FunctionNode*> previous;
    for (const auto& fn : before.functions) previous[key_of(fn)] = &fn;
    std::unordered_set<std::string> seen;
    DiffResult result;
    for (const auto& fn : after.functions) {
        const auto key = key_of(fn);
        seen.insert(key);
        const auto it = previous.find(key);
        if (it == previous.end()) {
            result.added.push_back(fn);
        } else if (it->second->id == fn.id) {
            result.unchanged.push_back(fn);
        } else {
            result.changed.emplace_back(*it->second, fn);
        }
    }
    for (const auto& fn : before.functions) {
        if (!seen.contains(key_of(fn))) result.removed.push_back(fn);
    }
    return result;
}

} // namespace anatomia::dag
