// Domain: platform-foundation
// Contract of anatomia::Expected: the subset shared with std::expected (AIFormat RULE_CODE_CPP C5.1).
#include "../../src/common/expected.hpp"

#include <iostream>
#include <memory>
#include <string>

using anatomia::Expected;
using anatomia::Unexpected;

namespace {
enum class Fault { first, second };

Expected<std::string, Fault> pick(bool ok) {
    if (!ok) return Unexpected(Fault::second);
    return std::string{"value"};
}

bool check_contract() {
    auto good = pick(true);
    const auto bad = pick(false);
    if (!good || !good.has_value() || *good != "value" || good->size() != 5) return false;
    if (bad || bad.has_value() || bad.error() != Fault::second) return false;
    good->append("!");
    if (good.value() != "value!") return false;
    // The error and value types may coincide.
    const Expected<int, int> same_error = Unexpected(7);
    const Expected<int, int> same_value = 7;
    if (same_error.has_value() || same_error.error() != 7 || !same_value.has_value()) return false;
    // Move-only values can be taken out.
    Expected<std::unique_ptr<int>, Fault> owner = std::make_unique<int>(3);
    const std::unique_ptr<int> taken = std::move(owner).value();
    return taken && *taken == 3;
}
} // namespace

int main() {
    if (check_contract()) return 0;
    std::cerr << "Expected contract mismatch\n";
    return 1;
}
