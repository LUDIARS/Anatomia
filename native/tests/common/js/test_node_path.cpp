#include "common/js/node_path.hpp"
#include "golden.hpp"

#include <lapilli/text.hpp>

#include <array>
#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>

namespace anatomia::js::test {
namespace {
namespace p = node_path::posix;
namespace w = node_path::win32;
// Check each operation independently, including parse fields and optional suffixes.
void check_path(const Json& row, bool win) {
    const auto& input = text(row.at("input"));
    const auto& base = text(row.at("base"));
    const auto& resolved = text(row.at("resolve"));
    const auto parsed = win ? w::parse(input) : p::parse(input);
    const Json fields{{"root", parsed.root},
                      {"dir", parsed.dir},
                      {"base", parsed.base},
                      {"ext", parsed.ext},
                      {"name", parsed.name}};
    LAPILLI_CHECK_EQ(fields, row.at("parse"));
    LAPILLI_CHECK_EQ(win ? w::normalize(input) : p::normalize(input), text(row.at("normalize")));
    LAPILLI_CHECK_EQ(win ? w::is_absolute(input) : p::is_absolute(input), row.at("isAbsolute"));
    LAPILLI_CHECK_EQ(win ? w::dirname(input) : p::dirname(input), text(row.at("dirname")));
    LAPILLI_CHECK_EQ(win ? w::basename(input) : p::basename(input), text(row.at("basename")));
    LAPILLI_CHECK_EQ(win ? w::extname(input) : p::extname(input), text(row.at("extname")));
    LAPILLI_CHECK_EQ(win ? w::join(base, input) : p::join(base, input), text(row.at("join")));
    const auto path = win ? w::resolve(base, input) : p::resolve(base, input);
    LAPILLI_CHECK_EQ(path.value(), resolved);
    const auto relative = win ? w::relative(base, resolved) : p::relative(base, resolved);
    auto expected_relative = text(row.at("relative"));
#ifdef _WIN32
    // Node resolves this device-less root against the current Windows volume.
    if (win && base == R"(C:\a\b)" && resolved == R"(\\?\)") {
        const auto volume = w::parse(lapilli::fs::to_utf8(std::filesystem::current_path())).root;
        expected_relative =
            lapilli::text::ascii_iequals(volume, "C:\\") ? R"(..\..\?)" : volume + "?";
    }
#endif
    LAPILLI_CHECK_EQ(relative.value(), expected_relative);
    if (row.contains("suffixes")) {
        for (const auto& pair : row.at("suffixes")) {
            const auto& suffix = text(pair.at(0));
            LAPILLI_CHECK_EQ(win ? w::basename(input, suffix) : p::basename(input, suffix),
                             text(pair.at(1)));
        }
    }
}

void check_paths(const Json& data, std::size_t count) {
    for (const auto* name : {"posix", "win32"}) {
        const auto& paths = data.at(name);
        LAPILLI_CHECK_EQ(paths.size(), count);
        for (const auto& row : paths) check_path(row, std::string_view{name} == "win32");
    }
}

// Node path, both dialects on every host.
void node_paths() {
    const auto data = read("js/path.json");
    check_paths(data, 23);
}

// Node path suffixes, device paths, UNC shares, reserved names and dot segments.
void edge_paths() { check_paths(read("03/js.json").at("paths"), 27); }

// Multi-component joins and right-to-left resolution including drive-relative paths.
void multiple_parts() {
    const std::array<std::string_view, 4> parts{"", "C:/work", "..", "C:src"};
    LAPILLI_CHECK_EQ(w::resolve(parts).value(), "C:\\src");
    LAPILLI_CHECK_EQ(w::join(parts), "C:\\C:src");
    const std::array<std::string_view, 4> posix{"", "/repo", "..", "/src"};
    LAPILLI_CHECK_EQ(p::resolve(posix).value(), "/src");
    LAPILLI_CHECK_EQ(p::join(posix), "/src");
    LAPILLI_CHECK_EQ(p::relative(".", ".").value(), "");
    LAPILLI_CHECK_EQ(w::relative("C:/Work/İ", "c:/work/i̇/a").value(), "a");
    LAPILLI_CHECK_EQ(p::resolve(node_path::Parts{}).value(), p::resolve(".").value());
}

#ifndef _WIN32
// Exercise the real working directory without passing its name through a UTF-8 adapter.
void posix_cwd_bytes() {
    namespace fs = std::filesystem;
    const auto original = fs::current_path();
    const auto parent = fs::canonical(fs::temp_directory_path());
    const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
    for (const auto* name : {"ascii", "照会"}) {
        const auto dir = parent / ("anatomia-js-" + std::to_string(tick) + "-" + name);
        LAPILLI_CHECK(fs::create_directory(dir));
        fs::current_path(dir);
        const auto resolved = p::resolve(".");
        fs::current_path(original);
        LAPILLI_CHECK(fs::remove(dir));
        LAPILLI_CHECK_EQ(resolved.value(), dir.native());
    }
}

const lapilli::test::Register posix_cwd_case{"POSIX resolve preserves working directory bytes",
                                             posix_cwd_bytes};
#endif

const lapilli::test::Register node_paths_case{"Node path, both dialects on every host", node_paths};
const lapilli::test::Register edge_paths_case{
    "Node path suffixes, device paths, UNC shares, reserved names and dot segments", edge_paths};
const lapilli::test::Register multiple_parts_case{
    "Multi-component joins and right-to-left resolution including drive-relative paths",
    multiple_parts};
} // namespace
} // namespace anatomia::js::test
