#pragma once
#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <string>

namespace anatomia::js::test {
using lapilli::Json;
// Load a checked-in Node oracle under the CTest working directory.
inline Json read(const char* name) {
    return lapilli::json::parse(lapilli::fs::read_file_or_throw(name, 16U << 20));
}
// Borrow a string from a live JSON value. No conversion or defaulting.
inline const std::string& text(const Json& value) { return value.get_ref<const std::string&>(); }
} // namespace anatomia::js::test
