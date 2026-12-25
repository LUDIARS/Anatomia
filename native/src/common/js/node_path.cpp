#include "common/js/node_path.hpp"

#include "common/js/text.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <filesystem>
#include <ranges>
#include <system_error>
#include <utility>
#include <vector>

namespace anatomia::node_path {
namespace {
using View = std::string_view;
using Result = Expected<std::string, PathError>;
constexpr auto kMissing = View::npos;

bool drive(View path) noexcept {
    if (path.size() < 2 || path[1] != ':') return false;
    const auto letter = path.front();
    return ('a' <= letter && letter <= 'z') || ('A' <= letter && letter <= 'Z');
}

bool device_digit(View digit) {
    return (digit.size() == 1 && digit.front() >= '1' && digit.front() <= '9') || digit == "¹" ||
           digit == "²" || digit == "³";
}

// Windows device identifiers are ASCII case-insensitive, with three superscript digits.
bool reserved(View name) {
    if (name.size() < 3 || name.size() > 5) return false;
    std::string prefix{name.substr(0, 3)};
    for (char& letter : prefix)
        if ('a' <= letter && letter <= 'z') letter = static_cast<char>(letter - 'a' + 'A');
    if (name.size() == 3)
        return prefix == "AUX" || prefix == "CON" || prefix == "PRN" || prefix == "NUL";
    if (prefix != "COM" && prefix != "LPT") return false;
    return device_digit(name.substr(3));
}

View extension(View base) noexcept {
    if (base == "..") return {};
    for (auto pos = base.size(); pos > 1; --pos)
        if (base[pos - 1] == '.') return base.substr(pos - 1);
    return {};
}

struct Root {
    std::string device;
    std::size_t end = 0;
    bool absolute = false;
};

// Parsing preserves the spelling of a UNC share, including the separator after it.
// Resolution treats the device namespace (\\?\ or \\.\) as the root by itself.
enum class Operation : std::uint8_t { Parse, Resolve, Normalize };

struct Dialect {
    const char sep;
    const View separators;

    bool windows() const noexcept { return sep == '\\'; }
    bool slash(char letter) const noexcept { return separators.contains(letter); }
    bool absolute(View path) const noexcept {
        return (!path.empty() && slash(path.front())) ||
               (windows() && drive(path) && path.size() >= 3 && slash(path[2]));
    }

    // Distinguish a drive-relative name from a rooted drive and a UNC share.
    Root root(View path, Operation op) const {
        const bool rooted = absolute(path);
        if (!windows()) return {{}, rooted ? 1U : 0U, rooted};
        if (drive(path)) return {std::string{path.substr(0, 2)}, rooted ? 3U : 2U, rooted};
        if (!rooted) {
            const auto colon = path.find(':');
            if (op == Operation::Normalize && colon != kMissing && reserved(path.substr(0, colon)))
                return {std::string{path.substr(0, colon + 1)}, colon + 1, false};
            return {};
        }
        return unc(path, op);
    }

    // At least one separator is known. A second separator starts a UNC root
    // only when both server and share components are present.
    Root unc(View path, Operation op) const {
        const Root single{{}, 1, true};
        if (path.size() < 3 || !slash(path[1]) || slash(path[2])) return single;
        const auto end_host = path.find_first_of(separators, 2);
        if (end_host == kMissing) return single;
        const auto share = path.find_first_not_of(separators, end_host);
        if (share == kMissing) return single;
        const auto end = std::min(path.find_first_of(separators, share), path.size());
        if (op == Operation::Parse) return {{}, end < path.size() ? end + 1 : end, true};
        const auto host = path.substr(2, end_host - 2);
        if (host == "." || host == "?") {
            const auto colon = path.find(':', 4);
            if (op == Operation::Normalize && colon != kMissing &&
                reserved(path.substr(4, colon - 4)))
                return {"\\\\?\\" + std::string{path.substr(4, colon - 3)}, colon + 1, true};
            return {"\\\\" + std::string{host}, 4, true};
        }
        return {"\\\\" + std::string{host} + "\\" + std::string{path.substr(share, end - share)},
                end, true};
    }

    View last(View path, std::size_t start) const noexcept {
        const auto tail = path.substr(start);
        auto end = tail.size();
        while (end > 0 && slash(tail[end - 1])) --end;
        auto begin = end;
        while (begin > 0 && !slash(tail[begin - 1])) --begin;
        return tail.substr(begin, end - begin);
    }

    // The exact path can be removed, but a full component after a separator survives.
    std::string basename(View path, View suffix) const {
        if (suffix == path) return {};
        const auto start = windows() && drive(path) ? 2U : 0U;
        auto base = last(path, start);
        if (!suffix.empty() && suffix.size() <= path.size()) {
            if (base.size() > suffix.size() && base.ends_with(suffix))
                base.remove_suffix(suffix.size());
            else if (base.size() < suffix.size() && suffix.ends_with(base))
                return std::string{
                    path.substr(static_cast<std::size_t>(base.data() - path.data()))};
        }
        return std::string{base};
    }

    ParsedPath parse(View path) const {
        const auto prefix = root(path, Operation::Parse).end;
        const auto base = last(path, prefix);
        const auto begin =
            base.empty() ? prefix : static_cast<std::size_t>(base.data() - path.data());
        auto ext = extension(base);
        // POSIX parse("/..") counts the root when testing the special ".." component.
        if (!windows() && prefix == 1 && begin == prefix && base == "..") ext = base.substr(1);
        return {std::string{path.substr(0, prefix)},
                std::string{path.substr(0, begin > prefix ? begin - 1 : prefix)}, std::string{base},
                std::string{ext}, std::string{base.substr(0, base.size() - ext.size())}};
    }

    std::string dirname(View path) const {
        auto result = parse(path);
        if (!windows() && path.starts_with("//") && result.dir == "/" && !result.base.empty())
            return "//";
        return result.dir.empty() ? "." : result.dir;
    }

    std::vector<View> components(View path) const {
        std::vector<View> result;
        for (auto start = path.find_first_not_of(separators); start != kMissing;) {
            const auto end = path.find_first_of(separators, start);
            result.push_back(path.substr(start, end == kMissing ? kMissing : end - start));
            start = path.find_first_not_of(separators, end);
        }
        return result;
    }

    std::string assemble(Parts parts) const {
        std::string result;
        for (const auto part : parts) {
            if (part.empty()) continue;
            if (!result.empty()) result += sep;
            result += part;
        }
        return result;
    }

    // Retain leading parent segments only if the root is still unknown.
    std::string reduce(View tail, bool rooted) const {
        std::vector<View> stack;
        for (const auto part : components(tail)) {
            if (part == ".") continue;
            if (part == "..") {
                if (!stack.empty() && stack.back() != "..") {
                    stack.pop_back();
                    continue;
                }
                if (rooted) continue;
            }
            stack.push_back(part);
        }
        return assemble(stack);
    }

    // A normalized relative path must not acquire a drive prefix by dropping a "..".
    bool needs_prefix(View path, View tail, View device) const {
        const auto colon = path.find(':');
        if (device.empty() && colon != kMissing) {
            if (drive(tail)) return true;
            for (auto i = colon; i != kMissing; i = path.find(':', i + 1))
                if (i + 1 == path.size() || slash(path[i + 1])) return true;
        }
        // Node uses slice(0, indexOf(':')), also when indexOf returned -1.
        return reserved(path.substr(0, colon == kMissing ? path.size() - 1 : colon));
    }

    // An empty relative path normalizes to a dot, while root and trailing slash are preserved.
    std::string normalize(View path) const {
        if (path.empty()) return ".";
        const auto prefix = root(path, Operation::Normalize);
        auto tail = reduce(path.substr(prefix.end), prefix.absolute);
        if (tail.empty() && !prefix.absolute) tail = ".";
        if (!tail.empty() && slash(path.back())) tail += sep;
        if (prefix.absolute) return prefix.device + sep + tail;
        if (windows() && needs_prefix(path, tail, prefix.device))
            return ".\\" + prefix.device + tail;
        return prefix.device + tail;
    }

    // Only a UNC prefix in the first part survives joining. A reserved device
    // component also prevents normal dot-segment reduction on Windows.
    std::string join(Parts parts) const {
        auto joined = assemble(parts);
        if (windows() && !joined.empty()) {
            const auto first =
                *std::ranges::find_if(parts, [](View part) { return !part.empty(); });
            // A UNC prefix must already be present in the first nonempty argument.
            if (first.size() < 3 || !slash(first[0]) || !slash(first[1]) || slash(first[2])) {
                const auto leading = joined.find_first_not_of(separators);
                if (leading >= 2) joined.replace(0, leading, "\\");
            }
            for (const auto part : joined | std::views::split('\\')) {
                const View name{part.begin(), part.end()};
                const auto colon = name.find(':');
                if (colon != kMissing && reserved(name.substr(0, colon))) {
                    std::ranges::replace(joined, '/', '\\');
                    return joined;
                }
            }
        }
        return normalize(joined);
    }

    // Convert wide Windows paths to UTF-8. POSIX paths already hold the original bytes.
    Result cwd(View device) const {
        std::error_code error;
        auto path = std::filesystem::current_path(error);
        if (error) return Unexpected{PathError::CurrentDirectory};
#ifdef _WIN32
        if (!device.empty()) {
            path = std::filesystem::absolute(std::string{device} + ".", error);
            if (error) return std::string{device} + '\\';
        }
        const auto encoded = path.u8string();
        std::string result(std::bit_cast<const char*>(encoded.data()), encoded.size());
#else
        (void)device;
        auto result = path.native();
#endif
        if (!lapilli::text::is_valid_utf8(result)) return Unexpected{PathError::InvalidEncoding};
#ifdef _WIN32
        if (!windows()) {
            std::ranges::replace(result, '\\', '/');
            if (drive(result)) result.erase(0, 2);
        }
#endif
        return result;
    }

    using Decision = Expected<bool, PathError>;

    // Fold whole components so length-changing mappings preserve destination spelling.
    Decision equal(View left, View right) const {
        if (left == right) return true;
        if (!windows()) return false;
        const auto lhs = js::to_lower(left);
        const auto rhs = js::to_lower(right);
        if (!lhs || !rhs) {
            const auto error = !lhs ? lhs.error() : rhs.error();
            return Unexpected{error == js::TextError::InvalidEncoding ? PathError::InvalidEncoding
                                                                      : PathError::ResourceLimit};
        }
        return *lhs == *rhs;
    }

    struct Resolution {
        std::string device;
        std::string working; // Own cwd slices referenced by tails through the final reduction.
        bool rooted = false;
        std::vector<View> tails;
    };

    // A rooted path can still need a drive (e.g. resolve("C:/base", "/file")).
    Decision consume(Resolution& state, View part) const {
        const auto prefix = root(part, Operation::Resolve);
        if (!prefix.device.empty()) {
            if (!state.device.empty()) {
                const auto same = equal(state.device, prefix.device);
                if (!same || !*same) return same;
            } else
                state.device = prefix.device;
        }
        if (!state.rooted) {
            state.tails.push_back(part.substr(prefix.end));
            state.rooted = prefix.absolute;
        }
        return state.rooted && (!windows() || !state.device.empty());
    }

    // Borrow slices from the input and optional cwd until the last dot segment has been reduced.
    Result resolve(Parts parts) const noexcept {
        try {
            Resolution state;
            bool complete = false;
            for (auto it = parts.rbegin(); it != parts.rend() && !complete; ++it) {
                if (it->empty()) continue;
                const auto step = consume(state, *it);
                if (!step) return Unexpected{step.error()};
                complete = *step;
            }
            if (!complete) {
                auto dir = cwd(state.device);
                if (!dir) return Unexpected{dir.error()};
                state.working = std::move(dir).value();
                const auto step = consume(state, state.working);
                if (!step) return Unexpected{step.error()};
            }
            std::ranges::reverse(state.tails);
            const auto tail = reduce(assemble(state.tails), state.rooted);
            if (state.rooted) return state.device + sep + tail;
            return state.device.empty() && tail.empty() ? std::string{"."} : state.device + tail;
        } catch (...) {
            return Unexpected{PathError::ResourceLimit};
        }
    }

    // Keep the destination spelling even when the comparison folds case.
    Result difference(View source, View dest) const {
        const auto origin = components(source);
        const auto target = components(dest);
        std::size_t common = 0;
        for (; common < std::min(origin.size(), target.size()); ++common) {
            const auto same = equal(origin[common], target[common]);
            if (!same) return Unexpected{same.error()};
            if (!*same) break;
        }
        if (windows() && common == 0 && !origin.empty() && !target.empty())
            return std::string{dest};
        std::vector<View> parts(origin.size() - common, "..");
        for (const auto part : Parts{target}.subspan(common)) parts.push_back(part);
        return assemble(parts);
    }

    Result relative(View from, View to) const noexcept {
        try {
            if (from == to) return std::string{};
            const auto source = resolve(std::array{from});
            if (!source) return Unexpected{source.error()};
            const auto dest = resolve(std::array{to});
            if (!dest) return Unexpected{dest.error()};
            return difference(*source, *dest);
        } catch (...) {
            return Unexpected{PathError::ResourceLimit};
        }
    }
};

constexpr Dialect kPosix{'/', "/"};
constexpr Dialect kWindows{'\\', "/\\"};
} // namespace

std::string_view to_string(PathError error) noexcept {
    switch (error) {
        case PathError::CurrentDirectory: return "CurrentDirectory";
        case PathError::InvalidEncoding: return "InvalidEncoding";
        case PathError::ResourceLimit: return "ResourceLimit";
    }
    return "UnknownPathError";
}

namespace posix {
bool is_absolute(View path) noexcept { return kPosix.absolute(path); }
std::string normalize(View path) { return kPosix.normalize(path); }
std::string basename(View path, View suffix) { return kPosix.basename(path, suffix); }
std::string dirname(View path) { return kPosix.dirname(path); }
std::string extname(View path) { return std::string{extension(basename(path))}; }
ParsedPath parse(View path) { return kPosix.parse(path); }
std::string join(Parts parts) { return kPosix.join(parts); }
std::string join(View first, View second) { return join(std::array{first, second}); }
Result resolve(Parts parts) noexcept { return kPosix.resolve(parts); }
Result resolve(View base, View path) noexcept { return resolve(std::array{base, path}); }
Result relative(View from, View to) noexcept { return kPosix.relative(from, to); }
} // namespace posix

namespace win32 {
bool is_absolute(View path) noexcept { return kWindows.absolute(path); }
std::string normalize(View path) { return kWindows.normalize(path); }
std::string basename(View path, View suffix) { return kWindows.basename(path, suffix); }
std::string dirname(View path) { return kWindows.dirname(path); }
std::string extname(View path) { return std::string{extension(basename(path))}; }
ParsedPath parse(View path) { return kWindows.parse(path); }
std::string join(Parts parts) { return kWindows.join(parts); }
std::string join(View first, View second) { return join(std::array{first, second}); }
Result resolve(Parts parts) noexcept { return kWindows.resolve(parts); }
Result resolve(View base, View path) noexcept { return resolve(std::array{base, path}); }
Result relative(View from, View to) noexcept { return kWindows.relative(from, to); }
} // namespace win32
} // namespace anatomia::node_path
