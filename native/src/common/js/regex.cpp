#include "common/js/regex.hpp"

#include "common/js/regex_syntax.hpp"

#include <lapilli/text.hpp>

#include <libregexp.h>

#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <map>
#include <memory>
#include <unordered_map>
#include <utility>

namespace {
// One budget per operation (including all matches of replace/split).
// libregexp polls once every 10,000 iterations. Stack checks run during parsing.
using Bytecode = std::unique_ptr<std::uint8_t[]>;
struct Block {
    Bytecode data;
    std::size_t bytes;
};
struct RegexBudget {
    // libregexp and libunicode request realloc semantics. Keep the old block
    // alive until its replacement is registered, including on allocation failure.
    std::map<void*, Block> blocks;
    std::size_t polls = 0;
    std::uintptr_t first_frame = 0;
};
} // namespace

extern "C" int lre_check_timeout(void* opaque) {
    auto& budget = *static_cast<RegexBudget*>(opaque);
    return ++budget.polls >= 1024 ? 1 : 0;
}

extern "C" bool lre_check_stack_overflow(void* opaque, std::size_t requested) {
    auto& budget = *static_cast<RegexBudget*>(opaque);
    constexpr std::size_t kStackLimit = 512 * 1024;
    const auto current = std::bit_cast<std::uintptr_t>(__builtin_frame_address(0));
    auto& first = budget.first_frame;
    if (first == 0) first = current;
    const auto used = first >= current ? first - current : current - first;
    return used >= kStackLimit || requested > kStackLimit - used;
}

extern "C" void* lre_realloc(void* opaque, void* ptr, std::size_t size) {
    auto& blocks = static_cast<RegexBudget*>(opaque)->blocks;
    if (size == 0) {
        blocks.erase(ptr);
        return nullptr;
    }
    try {
        auto data = std::make_unique<std::uint8_t[]>(size);
        const auto old = blocks.find(ptr);
        if (old != blocks.end())
            std::copy_n(old->second.data.get(), std::min(size, old->second.bytes), data.get());
        auto* result = data.get();
        blocks.emplace(result, Block{std::move(data), size});
        if (old != blocks.end()) blocks.erase(old);
        return result;
    } catch (...) {
        return nullptr;
    }
}

namespace anatomia::js {
namespace {
using Units = std::u16string_view;
using Hit = std::optional<RegexMatch>;
using Search = Expected<Hit, RegexError>;
using Split = std::vector<RegexCapture>;

Unexpected<RegexError> failure(RegexErrorCode code) noexcept {
    return Unexpected{RegexError{code, {}}};
}

std::size_t advance(Units text, std::size_t pos, bool unicode) noexcept {
    if (unicode && pos + 1 < text.size() && text[pos] >= 0xD800 && text[pos] <= 0xDBFF &&
        text[pos + 1] >= 0xDC00 && text[pos + 1] <= 0xDFFF)
        return pos + 2;
    return pos + 1;
}

bool digit(char16_t unit) noexcept { return unit >= u'0' && unit <= u'9'; }

// Return how many characters following '$' have been consumed. Nonexistent
// numbers leave the token literal. Unmatched captures expand to an empty string.
std::size_t numbered(Units token, const RegexMatch& hit, std::u16string& output) {
    auto index = static_cast<std::size_t>(token.front() - u'0');
    std::size_t width = 1;
    if (token.size() >= 2 && digit(token[1])) {
        const auto pair = index * 10 + static_cast<std::size_t>(token[1] - u'0');
        if (pair > 0 && pair <= hit.captures.size()) {
            index = pair;
            width = 2;
        }
    }
    if (index == 0 || index > hit.captures.size()) return 0;
    const auto& value = hit.captures[index - 1];
    if (value) output += *value;
    return width;
}

std::size_t named(Units token, const RegexMatch& hit, std::u16string& output) {
    if (hit.groups.empty()) return 0;
    const auto end = token.find(u'>', 1);
    if (end == Units::npos) return 0;
    const auto name = lapilli::text::to_utf8(token.substr(1, end - 1));
    const auto* value = hit.groups.get(name);
    if (value && *value) output += **value;
    return end + 1;
}

// One ECMAScript GetSubstitution token, after the dollar sign.
std::size_t expand(Units source, Units token, const RegexMatch& hit, std::u16string& output) {
    switch (token.front()) {
        case u'$': output += u'$'; break;
        case u'&': output += hit.text; break;
        case u'\x60': output += source.substr(0, hit.index); break;
        case u'\'': output += source.substr(hit.index + hit.text.size()); break;
        case u'<': return named(token, hit, output);
        default: return digit(token.front()) ? numbered(token, hit, output) : 0;
    }
    return 1;
}

std::u16string substitute(Units source, Units replacement, const RegexMatch& hit) {
    std::u16string result;
    for (std::size_t i = 0; i < replacement.size(); ++i) {
        if (replacement[i] == u'$' && i + 1 < replacement.size()) {
            const auto used = expand(source, replacement.substr(i + 1), hit, result);
            if (used != 0) {
                i += used;
                continue;
            }
        }
        result += replacement[i];
    }
    return result;
}
} // namespace

namespace {
// The immutable result of a compilation. Expressions with the same pattern and flags share it.
struct Program {
    Bytecode code;
    int flags = 0;
    std::vector<std::string> names;

    bool load_names() {
        const char* name = lre_get_groupnames(code.get());
        if (!name) return true;
        const auto count = lre_get_capture_count(code.get());
        for (int i = 1; i < count; ++i) {
            if (*name && std::ranges::find(names, name) != names.end()) return false;
            names.emplace_back(name);
            name += names.back().size() + LRE_GROUP_NAME_TRAILER_LEN;
        }
        return true;
    }
};

// Callers build their expressions in place, as the Node version does with V8, which keeps the
// compiled code. Without this a scan spends most of its time in the compiler. The cache starts
// over when it is full, since a pattern can hold a name from the source.
using Programs = std::unordered_map<std::string, std::shared_ptr<const Program>>;
constexpr std::size_t kMaxPrograms = 512;
Programs& programs() {
    thread_local Programs cache;
    return cache;
}
} // namespace

struct Regex::Impl {
    std::shared_ptr<const Program> program;
    std::size_t cursor = 0;

    bool global() const noexcept { return (program->flags & LRE_FLAG_GLOBAL) != 0; }
    bool sticky() const noexcept { return (program->flags & LRE_FLAG_STICKY) != 0; }
    bool unicode() const noexcept {
        return (program->flags & (LRE_FLAG_UNICODE | LRE_FLAG_UNICODE_SETS)) != 0;
    }

    // Convert QuickJS capture addresses to owned UTF-16 slices before input is released.
    Search search(Units input, std::size_t offset, RegexBudget& budget) const {
        if (offset > input.size()) return Hit{};
        const auto* code = program->code.get();
        const auto& names = program->names;
        // libregexp shifts clen and cindex left by one for a UTF-16 buffer.
        const auto length = input.size();
        if (length > static_cast<std::size_t>(std::numeric_limits<int>::max() / 2))
            return failure(RegexErrorCode::ResourceLimit);
        const auto* base = std::bit_cast<const std::uint8_t*>(input.data());
        std::vector<std::uint8_t*> slots(static_cast<std::size_t>(lre_get_alloc_count(code)));
        const int status = lre_exec(slots.data(), code, base, static_cast<int>(offset),
                                    static_cast<int>(length), 1, &budget);
        if (status == 0) return Hit{};
        if (status == LRE_RET_TIMEOUT) return failure(RegexErrorCode::Timeout);
        if (status == LRE_RET_MEMORY_ERROR) return failure(RegexErrorCode::ResourceLimit);
        if (status != 1) return failure(RegexErrorCode::ExecutionFailed);
        const auto position = [&](std::size_t slot) {
            return static_cast<std::size_t>(slots[slot] - base) / sizeof(char16_t);
        };
        RegexMatch hit;
        hit.index = position(0);
        hit.text = input.substr(hit.index, position(1) - hit.index);
        const auto count = static_cast<std::size_t>(lre_get_capture_count(code));
        hit.captures.reserve(count - 1);
        for (std::size_t i = 1; i < count; ++i) {
            const auto slot = 2 * i;
            if (slots[slot]) {
                const auto start = position(slot);
                hit.captures.emplace_back(input.substr(start, position(slot + 1) - start));
            } else
                hit.captures.emplace_back(std::nullopt);
            if (!names.empty() && !names[i - 1].empty())
                hit.groups.set(names[i - 1], hit.captures.back());
        }
        return Hit{std::move(hit)};
    }

    Search execute(Units input, RegexBudget& budget) {
        const bool track = sticky() || global();
        auto hit = search(input, track ? cursor : 0, budget);
        if (track && hit) cursor = *hit ? (*hit)->index + (*hit)->text.size() : 0;
        return hit;
    }

    Expected<std::u16string, RegexError> replace(Units input, const Replacer& replacer) {
        if (global()) cursor = 0;
        RegexBudget budget;
        // JS completes matching before calling user code, which can itself access lastIndex.
        std::vector<RegexMatch> hits;
        do {
            auto match = execute(input, budget);
            if (!match) return Unexpected{match.error()};
            if (!*match) break;
            hits.push_back(std::move(**match));
            if (global() && hits.back().text.empty()) cursor = advance(input, cursor, unicode());
        } while (global());
        std::size_t copied = 0;
        std::u16string output;
        for (const auto& hit : hits) {
            output += input.substr(copied, hit.index - copied);
            output += replacer(hit);
            copied = hit.index + hit.text.size();
        }
        output += input.substr(copied);
        return output;
    }

    static bool append_separator(Split& parts, Units prefix, const RegexMatch& hit,
                                 std::uint32_t limit) {
        parts.emplace_back(prefix);
        for (const auto& capture : hit.captures) {
            if (parts.size() == limit) break;
            parts.push_back(capture);
        }
        return parts.size() == limit;
    }

    // A sticky separator can miss at the current offset and still match later.
    Search separator(Units input, std::size_t pos, RegexBudget& budget) const {
        auto hit = search(input, pos, budget);
        while (hit && !*hit && sticky() && pos < input.size()) {
            pos = advance(input, pos, unicode());
            hit = search(input, pos, budget);
        }
        return hit;
    }

    // Match from each eligible boundary, without touching the caller's cursor.
    Expected<Split, RegexError> split(Units input, std::uint32_t limit) const {
        Split parts;
        if (limit == 0) return parts;
        RegexBudget budget;
        std::size_t start = 0;
        std::size_t pos = 0;
        do {
            const auto result = separator(input, pos, budget);
            if (!result) return Unexpected{result.error()};
            if (!*result) break;
            if (input.empty()) return parts;
            const auto& hit = **result;
            if (hit.index == input.size()) break;
            const auto end = hit.index + hit.text.size();
            if (end == start) {
                pos = advance(input, pos, unicode());
                continue;
            }
            if (append_separator(parts, input.substr(start, hit.index - start), hit, limit))
                return parts;
            start = pos = end;
        } while (pos < input.size());
        parts.emplace_back(input.substr(start));
        return parts;
    }
};

std::string_view to_string(RegexErrorCode code) noexcept {
    switch (code) {
        case RegexErrorCode::InvalidPattern: return "InvalidPattern";
        case RegexErrorCode::InvalidFlags: return "InvalidFlags";
        case RegexErrorCode::Timeout: return "Timeout";
        case RegexErrorCode::ResourceLimit: return "ResourceLimit";
        case RegexErrorCode::ExecutionFailed: return "ExecutionFailed";
    }
    return "UnknownRegexError";
}

Regex::Regex(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
Regex::Regex(Regex&&) noexcept = default;
Regex& Regex::operator=(Regex&& other) noexcept = default;
Regex::~Regex() noexcept = default;

// Compile once per thread and transfer the generated bytecode out of the temporary allocator.
Expected<Regex, RegexError> Regex::compile(std::string_view pattern,
                                           std::string_view flags) noexcept {
    try {
        const auto mask = syntax::parse_flags(flags);
        if (!mask) return Unexpected{mask.error()};
        if (!lapilli::text::is_valid_utf8(pattern)) return failure(RegexErrorCode::InvalidPattern);
        if (syntax::has_modifiers(pattern, *mask))
            return Unexpected{syntax::invalid(pattern, *mask, "invalid group")};
        auto& known = programs();
        const auto key = std::to_string(*mask) + "/" + std::string{pattern};
        auto impl = std::make_unique<Impl>();
        if (const auto found = known.find(key); found != known.end()) {
            impl->program = found->second;
            return Regex{std::move(impl)};
        }
        const auto source = syntax::encode_pattern(pattern, *mask);
        auto program = std::make_shared<Program>();
        program->flags = *mask;
        constexpr int kMessageCapacity = 256;
        std::array<char, kMessageCapacity> message{};
        int length = 0;
        RegexBudget budget;
        auto* compiled = lre_compile(&length, message.data(), kMessageCapacity, source.c_str(),
                                     source.size(), *mask, &budget);
        if (!compiled) {
            const std::string_view reason{message.data()};
            if (reason == "out of memory" || reason == "stack overflow")
                return failure(RegexErrorCode::ResourceLimit);
            return Unexpected{syntax::invalid(pattern, *mask, reason)};
        }
        program->code = std::move(budget.blocks.at(compiled).data);
        if (!program->load_names())
            return Unexpected{syntax::invalid(pattern, *mask, "duplicate group name")};
        if (known.size() >= kMaxPrograms) known.clear();
        impl->program = std::move(program);
        known.emplace(key, impl->program);
        return Regex{std::move(impl)};
    } catch (...) {
        return failure(RegexErrorCode::ResourceLimit);
    }
}

std::size_t Regex::last_index() const noexcept { return impl_->cursor; }

void Regex::set_last_index(std::size_t index) noexcept { impl_->cursor = index; }

Search Regex::exec(std::string_view input) noexcept {
    try {
        RegexBudget budget;
        return impl_->execute(lapilli::text::to_utf16(input), budget);
    } catch (...) {
        return failure(RegexErrorCode::ResourceLimit);
    }
}

Expected<bool, RegexError> Regex::test(std::string_view input) noexcept {
    auto result = exec(input);
    if (!result) return failure(result.error().code);
    return result->has_value();
}

Expected<std::u16string, RegexError> Regex::replace(std::string_view input,
                                                    std::string_view replacement) noexcept {
    try {
        const auto source = lapilli::text::to_utf16(input);
        const auto pattern = lapilli::text::to_utf16(replacement);
        return impl_->replace(
            source, [&](const RegexMatch& hit) { return substitute(source, pattern, hit); });
    } catch (...) {
        return failure(RegexErrorCode::ResourceLimit);
    }
}

Expected<std::u16string, RegexError> Regex::replace(std::string_view input,
                                                    const Replacer& replacer) noexcept {
    try {
        return impl_->replace(lapilli::text::to_utf16(input), replacer);
    } catch (const std::bad_alloc&) {
        return failure(RegexErrorCode::ResourceLimit);
    } catch (...) {
        return failure(RegexErrorCode::ExecutionFailed);
    }
}

Expected<Split, RegexError> Regex::split(std::string_view input,
                                         std::uint32_t limit) const noexcept {
    try {
        return impl_->split(lapilli::text::to_utf16(input), limit);
    } catch (...) {
        return failure(RegexErrorCode::ResourceLimit);
    }
}
} // namespace anatomia::js
