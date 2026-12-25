#include "web/idle.hpp"

#include <lapilli/test/check.hpp>

namespace web = anatomia::web;

constexpr auto kIdleTimeout = "idle default, explicit disable, finite JS numbers and timer cap";
LAPILLI_TEST(kIdleTimeout) {
    LAPILLI_CHECK_EQ(web::resolve_idle_ms(""), 10'800'000.0);
    for (const auto* value : {"0", "-1", " ", "nope", "Infinity", "1e500", "5000ms"})
        LAPILLI_CHECK_EQ(web::resolve_idle_ms(value), 0.0);
    for (const auto* value : {"5000", " 5e3 ", "0x1388"})
        LAPILLI_CHECK_EQ(web::resolve_idle_ms(value), 5000.0);
    LAPILLI_CHECK_EQ(web::check_interval_ms(web::kDefaultIdleMs), 60000.0);
    LAPILLI_CHECK_EQ(web::check_interval_ms(5000), 5000.0);
    LAPILLI_CHECK(!web::should_shutdown(100, 5099, 5000));
    LAPILLI_CHECK(web::should_shutdown(100, 5100, 5000));
    LAPILLI_CHECK(!web::should_shutdown(0, 1e15, 0));
}
