// The algorithm of e_log2.c and k_log.h in FreeBSD msun, which V8 uses for Math.log2:
// Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
// Developed at SunSoft, a Sun Microsystems, Inc. business. Permission to use, copy, modify, and
// distribute this software is freely granted, provided that this notice is preserved.
#include "web_cache/log2.hpp"

#include <bit>

// A fused multiplication would round once where V8 rounds twice.
#pragma clang fp contract(off)

namespace anatomia::web_cache {
namespace {
constexpr double kInvLn2Hi = 0x1.71547652p+0;
constexpr double kInvLn2Lo = 0x1.705fc2eefa2p-33;

// log(1 + f) - (f - f * f / 2) for f in [sqrt(2) / 2 - 1, sqrt(2) - 1].
double log1p_tail(double f) noexcept {
    const double s = f / (2.0 + f);
    const double z = s * s;
    const double w = z * z;
    const double even = w * (3.999999999940941908e-01 +
                             w * (2.222219843214978396e-01 + w * 1.531383769920937332e-01));
    const double odd = z * (6.666666666666735130e-01 +
                            w * (2.857142874366239149e-01 +
                                 w * (1.818357216161805012e-01 + w * 1.479819860511658591e-01)));
    return s * (0.5 * f * f + (odd + even));
}
} // namespace

double js_log2(std::uint32_t count) noexcept {
    if (count <= 1) return 0;
    const auto bits = std::bit_cast<std::uint64_t>(static_cast<double>(count));
    const std::uint64_t fraction = bits & 0x000fffffffffffffULL;
    // Halve the mantissa above sqrt(2), and count the halving in the exponent.
    const std::uint64_t carry = ((fraction >> 32U) + 0x95f64U) & 0x100000U;
    const auto exponent = static_cast<int>((bits >> 52U) - 1023U + (carry >> 20U));
    const double f = std::bit_cast<double>(fraction | ((carry ^ 0x3ff00000U) << 32U)) - 1.0;
    const double half_square = 0.5 * f * f;
    // Keep the high part exact in the product with the split constant.
    const double hi = std::bit_cast<double>(std::bit_cast<std::uint64_t>(f - half_square) &
                                            0xffffffff00000000ULL);
    const double lo = (f - hi) - half_square + log1p_tail(f);
    const double value_hi = hi * kInvLn2Hi;
    double value_lo = (lo + hi) * kInvLn2Lo + lo * kInvLn2Hi;
    const double whole = exponent;
    const double sum = whole + value_hi;
    value_lo += (whole - sum) + value_hi;
    return value_lo + sum;
}

} // namespace anatomia::web_cache
