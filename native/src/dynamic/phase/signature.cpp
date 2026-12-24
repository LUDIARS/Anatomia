#include "dynamic/phase/signature.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <set>

namespace anatomia::dynamic {
Expected<PhaseSignature, TraceError> frame_signature(const StitchedFrame& frame,
                                                     const SignatureOptions& options) {
    PhaseSignature result;
    auto& names = result.domains;
    names = frame.active_domains;
    if (options.top_k && *options.top_k > 0 && static_cast<double>(names.size()) > *options.top_k) {
        std::ranges::sort(names, [&](const auto& a, const auto& b) {
            const double left = frame.domain_times.get_copy(a).value_or(0);
            const double right = frame.domain_times.get_copy(b).value_or(0);
            return left == right ? lapilli::text::js_compare(a, b) < 0 : left > right;
        });
        names.resize(static_cast<std::size_t>(*options.top_k));
    }
    std::ranges::sort(names, lapilli::text::JsLess{});
    if (options.use_hot_domain.value_or(true) && frame.hot_zone &&
        !frame.hot_zone->domain.empty()) {
        result.hot_domain = frame.hot_zone->domain;
    }
    const Json canonical = {{"domains", names},
                            {"hot", result.hot_domain ? Json(*result.hot_domain) : Json(nullptr)}};
    try {
        result.id = lapilli::crypto::sha256_hex(lapilli::json::stringify(canonical));
    } catch (const lapilli::crypto::CryptoError&) {
        return Unexpected{TraceError::Digest};
    }
    return result;
}

double domain_set_jaccard(std::span<const std::string> a, std::span<const std::string> b) {
    const std::set<std::string> left(a.begin(), a.end());
    const std::set<std::string> right(b.begin(), b.end());
    const auto common =
        std::ranges::count_if(left, [&](const auto& item) { return right.contains(item); });
    const auto total = left.size() - static_cast<std::size_t>(common) + right.size();
    return total == 0 ? 1 : static_cast<double>(common) / static_cast<double>(total);
}
} // namespace anatomia::dynamic
