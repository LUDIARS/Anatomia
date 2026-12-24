// Domain: platform-foundation
#include "common/js/gzip.hpp"
#include "common/js/node_path.hpp"
#include "common/js/object.hpp"
#include "common/js/regex.hpp"
#include "common/js/text.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace anatomia::js {

// Compile consumer expressions without linking an engine. Test behavior in the implementation PR.
static_assert(!std::is_copy_constructible_v<Regex>);
static_assert(std::is_nothrow_move_constructible_v<Regex>);
static_assert(std::is_nothrow_move_assignable_v<Regex>);
static_assert(requires(Regex& re, std::string_view s, const Regex::Replacer& fn) {
    { Regex::compile(s) } -> std::same_as<Expected<Regex, RegexError>>;
    { Regex::compile(s, "gu") } -> std::same_as<Expected<Regex, RegexError>>;
    { re.test(s) } -> std::same_as<Expected<bool, RegexError>>;
    { re.exec(s) } -> std::same_as<Expected<std::optional<RegexMatch>, RegexError>>;
    { re.replace(s, "$1") } -> std::same_as<Expected<std::u16string, RegexError>>;
    { re.replace(s, fn) } -> std::same_as<Expected<std::u16string, RegexError>>;
    { re.split(s) } -> std::same_as<Expected<std::vector<RegexCapture>, RegexError>>;
    { re.last_index() } -> std::same_as<std::size_t>;
    re.set_last_index(0);
});

static_assert(requires(std::string_view s, lapilli::Json& json) {
    { locale_compare(s, s) } -> std::same_as<Expected<int, TextError>>;
    { normalize_nfc(s) } -> std::same_as<Expected<std::string, TextError>>;
    { normalize_nfd(s) } -> std::same_as<Expected<std::string, TextError>>;
    { normalize_nfkc(s) } -> std::same_as<Expected<std::string, TextError>>;
    { normalize_nfkd(s) } -> std::same_as<Expected<std::string, TextError>>;
    { to_lower(s) } -> std::same_as<Expected<std::string, TextError>>;
    { is_array_index(s) } -> std::same_as<bool>;
    { order_keys(json) } -> std::same_as<void>;
    { gzip(s) } -> std::same_as<Expected<std::string, GzipError>>;
    { gunzip(s, 1024) } -> std::same_as<Expected<std::string, GzipError>>;
});

LAPILLI_TEST("a retained match owns raw UTF-16 and distinguishes absent from empty captures") {
    RegexMatch retained;
    {
        const std::u16string input = u"A\U0001F600B";
        RegexMatch match;
        match.index = 1;
        match.text = input.substr(match.index, 1);
        match.captures = {std::nullopt, std::u16string{}, match.text};
        match.groups.set("missing", match.captures.at(0));
        match.groups.set("empty", match.captures.at(1));
        retained = match;
    }
    LAPILLI_CHECK_EQ(retained.index, 1U);
    LAPILLI_CHECK_EQ(retained.text.size(), 1U);
    LAPILLI_CHECK_EQ(retained.text.at(0), static_cast<char16_t>(0xD83D));
    LAPILLI_CHECK(!retained.captures.at(0));
    LAPILLI_CHECK(retained.captures.at(1).value().empty());
    LAPILLI_CHECK_EQ(retained.captures.at(2), retained.text);
    LAPILLI_CHECK(!retained.groups.get_copy("missing").value().has_value());
    LAPILLI_CHECK(retained.groups.get_copy("empty").value().value().empty());
}

} // namespace anatomia::js

namespace anatomia::node_path {

static_assert(posix::kSep == '/' && win32::kSep == '\\');
static_assert(requires(std::string_view s, Parts parts) {
    { posix::parse(s) } -> std::same_as<ParsedPath>;
    { win32::parse(s) } -> std::same_as<ParsedPath>;
    { posix::join(parts) } -> std::same_as<std::string>;
    { win32::join(parts) } -> std::same_as<std::string>;
    { posix::resolve(s, s) } -> std::same_as<Expected<std::string, PathError>>;
    { win32::resolve(s, s) } -> std::same_as<Expected<std::string, PathError>>;
    { posix::relative(s, s) } -> std::same_as<Expected<std::string, PathError>>;
    { win32::relative(s, s) } -> std::same_as<Expected<std::string, PathError>>;
});

} // namespace anatomia::node_path
