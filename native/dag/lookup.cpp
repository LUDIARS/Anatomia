#include "source.hpp"

#include <algorithm>
#include <optional>
#include <utility>

namespace anatomia::dag {
namespace {
std::optional<std::string> fold(std::string_view name) {
    std::string lowered{name};
    for (auto& c : lowered) {
        if (static_cast<unsigned char>(c) >= 128) return std::nullopt;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    }
    return lowered;
}

// Node's localeCompare orders identifier punctuation before digits. Restrict
// the fallback to the observed ASCII symbol alphabet, without a locale dependency.
std::optional<std::string> sort_key(std::string lower) {
    constexpr std::string_view alphabet = " _:$0123456789abcdefghijklmnopqrstuvwxyz";
    for (auto& c : lower) {
        const auto index = alphabet.find(c);
        if (index == std::string_view::npos) return std::nullopt;
        c = static_cast<char>(index);
    }
    return lower;
}
}

std::expected<std::vector<std::size_t>, SourceError>
lookup(std::span<const SourceAnchor> functions, std::string_view name, Lookup mode) {
    if (name.empty()) return std::unexpected(SourceError::unsupported);
    std::vector<std::size_t> matches;
    for (std::size_t i = 0; i < functions.size(); ++i) {
        const auto& fn = functions[i].normalized;
        if ((mode == Lookup::qualified ? fn.qualified_name : fn.name) == name) matches.push_back(i);
    }
    if (mode == Lookup::qualified) return matches;
    // Node findSymbol falls back only on an exact miss. Locale-independent
    // comparisons are limited to ASCII in this standalone adapter.
    if (matches.empty()) {
        std::vector<std::string> keys(functions.size());
        const auto needle = fold(name);
        if (!needle) return std::unexpected(SourceError::unsupported);
        for (std::size_t i = 0; i < functions.size(); ++i) {
            const auto key = fold(functions[i].normalized.name);
            if (!key) return std::unexpected(SourceError::unsupported);
            if (!key->contains(*needle)) continue;
            auto order = sort_key(*key);
            if (!order) return std::unexpected(SourceError::unsupported);
            keys[i] = std::move(*order);
            matches.push_back(i);
        }
        std::stable_sort(matches.begin(), matches.end(), [&](auto lhs, auto rhs) {
            const auto& a = functions[lhs];
            const auto& b = functions[rhs];
            if (a.start_line != b.start_line) return a.start_line < b.start_line;
            const auto& x = a.normalized.name;
            const auto& y = b.normalized.name;
            return keys[lhs] != keys[rhs] ? keys[lhs] < keys[rhs] : x > y;
        });
    }
    constexpr std::size_t default_limit = 20;
    if (matches.size() > default_limit) matches.resize(default_limit);
    return matches;
}
}
