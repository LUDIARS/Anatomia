#pragma once
#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>

namespace anatomia::cache::test {
// Load only the immutable Node output in the CTest working directory.
inline lapilli::Json reference() {
    return lapilli::json::parse(lapilli::fs::read_file_or_throw("cache.json", lapilli::unlimited));
}
} // namespace anatomia::cache::test
