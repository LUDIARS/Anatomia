#include "corpus_cases.hpp"

namespace anatomia::knowledge {
namespace {
constexpr auto kReplay = "replay the scene reader corpus and empty input";
LAPILLI_TEST(kReplay) {
    cases::replay_projection_corpus(
        {"current.seed", "incomplete.seed", "minimal.seed", "annotation.seed"});
}
} // namespace
} // namespace anatomia::knowledge
