#include "graph/order.hpp"

#include <unicode/coll.h>
#include <unicode/locid.h>
#include <unicode/unistr.h>

#include <memory>
#include <stdexcept>

namespace anatomia::graph::detail {
namespace {
std::unique_ptr<icu::Collator> make_collator() {
    UErrorCode status = U_ZERO_ERROR;
    std::unique_ptr<icu::Collator> result{
        icu::Collator::createInstance(icu::Locale::getUS(), status)};
    if (U_FAILURE(status) || !result)
        throw std::runtime_error("Unable to open the ICU en-US collator");
    return result;
}
} // namespace
int compare(std::string_view left, std::string_view right) {
    if (left == right) return 0;
    static const auto collator = make_collator();
    UErrorCode status = U_ZERO_ERROR;
    const auto result = collator->compareUTF8(left, right, status);
    if (U_FAILURE(status)) throw std::runtime_error("ICU en-US comparison failed");
    return result;
}
std::string lower(std::string_view text) {
    auto value = icu::UnicodeString::fromUTF8(text);
    value.toLower(icu::Locale::getRoot());
    std::string result;
    value.toUTF8String(result);
    return result;
}
} // namespace anatomia::graph::detail
