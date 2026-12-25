#include "../fs/test_tree.hpp"
#include "spec/stability.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <filesystem>

namespace anatomia::spec {
namespace {
using fs::test::TestTree;
constexpr auto kArtifact = ".anatomia/link-stability.json";

Link proposal(std::string from, double confidence,
              LinkEvidence evidence = LinkEvidence::Structural) {
    return {{std::move(from)}, "節", confidence, evidence, {}};
}

// Compare the returned map and the persisted bytes independently with the Node writer.
void replay(const TestTree& repo, std::string_view fingerprint, const std::vector<Link>& links,
            const Json& snapshot) {
    const auto result = record_analysis(repo.root(), links, fingerprint);
    LAPILLI_CHECK(result);
    const auto bytes = snapshot.get<std::string>();
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(repo.file(kArtifact), 10000), bytes);
    const auto entries = lapilli::json::parse(bytes).at("entries");
    LAPILLI_CHECK_EQ(result->size(), entries.size());
    for (const auto& [key, entry] : *result) {
        const auto& expected = entries.at(key);
        LAPILLI_CHECK_EQ(entry.streak, expected.at("streak").get<double>());
        LAPILLI_CHECK_EQ(entry.last_confidence, expected.at("lastConfidence").get<double>());
        LAPILLI_CHECK_EQ(entry.last_fingerprint, expected.at("lastFingerprint").get<std::string>());
    }
}

constexpr auto kRecord = "fold the previous observation per pair and persist Node's v1 bytes";
LAPILLI_TEST(kRecord) {
    const TestTree repo;
    const auto snapshots =
        lapilli::json::parse(lapilli::fs::read_file_or_throw("core.json", 10000)).at("stability");
    replay(repo, "fp1",
           {proposal("a", 0.6), proposal("b", 0.5, LinkEvidence::Semantic), proposal("gone", 0.9)},
           snapshots.at(0));
    replay(repo, "fp1", {proposal("b", 0.1), proposal("a", 0.9), proposal("new", 0.4)},
           snapshots.at(1));
    replay(repo, "fp2",
           {proposal("b", 0.5), proposal("a", 0.7), proposal("new", 1, LinkEvidence::Explicit)},
           snapshots.at(2));
    replay(repo, "fp3", {proposal("b", 0.4), proposal("a", 0.8), proposal("a", 0.9)},
           snapshots.at(3));
    replay(repo, "fp3", {}, snapshots.at(4));
}

constexpr auto kInvalid = "refuse malformed stability state without overwriting the input";
LAPILLI_TEST(kInvalid) {
    const TestTree repo;
    for (const auto* input :
         {"{", R"({"version":2,"entries":{}})", R"({"version":1,"entries":null})",
          R"({"version":1,"entries":{"a::節":{"streak":false}}})"}) {
        repo.write(kArtifact, input);
        const auto result = record_analysis(repo.root(), {}, "fp");
        LAPILLI_CHECK(!result && result.error().code == SpecError::MalformedStability);
        LAPILLI_CHECK(!result.error().message.empty());
        LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(repo.file(kArtifact), 10000), input);
    }
}

constexpr auto kIo = "distinguish an absent file from failed reads and writes";
LAPILLI_TEST(kIo) {
    const TestTree repo;
    const auto initial = load_stability(repo.root());
    LAPILLI_CHECK(initial && initial->empty());
    LAPILLI_CHECK(std::filesystem::create_directories(repo.file(kArtifact)));
    const auto read = record_analysis(repo.root(), {}, "fp");
    LAPILLI_CHECK(!read && read.error().code == SpecError::ReadFailed);
    const auto saved = save_stability(repo.root(), {});
    LAPILLI_CHECK(!saved && saved.error().code == SpecError::WriteFailed);
    LAPILLI_CHECK(std::filesystem::is_directory(repo.file(kArtifact)));
}
} // namespace
} // namespace anatomia::spec
