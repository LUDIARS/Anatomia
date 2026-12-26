#include "corpus_cases.hpp"

namespace anatomia::knowledge {
namespace {
constexpr auto kReplay = "replay the entrypoint project reader corpus and empty input";
LAPILLI_TEST(kReplay) {
    cases::replay_projection_corpus(
        {"current.seed", "incomplete.seed", "minimal.seed", "log.seed"});
}
} // namespace
} // namespace anatomia::knowledge
