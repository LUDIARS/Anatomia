#include "projection_text.hpp"

#include "common/js/text.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/json.hpp>

#include <stdexcept>

namespace anatomia::knowledge::detail {
std::string okf_file_name(std::string_view id, std::string_view fallback) {
    const auto pos = id.rfind('/');
    const auto tail = pos == std::string_view::npos ? id : id.substr(pos + 1);
    std::string readable;
    bool replacing = false;
    constexpr std::string_view kAllowed =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._~-";
    for (auto c : tail) {
        if (kAllowed.contains(c)) {
            readable += c;
            replacing = false;
        } else if (!replacing) {
            readable += '-';
            replacing = true;
        }
    }
    if (readable.empty()) readable = fallback;
    return readable + "-" + lapilli::crypto::sha256_hex(id).substr(0, 10) + ".md";
}

std::string yaml_string(std::string_view value) {
    const auto normalized = js::normalize_nfc(value);
    if (!normalized) throw std::invalid_argument(std::string{js::to_string(normalized.error())});
    return lapilli::json::stringify(*normalized);
}
} // namespace anatomia::knowledge::detail
