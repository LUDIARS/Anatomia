#pragma once

#include "knowledge/cases.hpp"
#include "knowledge/error.hpp"
#include "project/types.hpp"

#include <bit>
#include <cstdint>
#include <cstdlib>
#include <span>

namespace anatomia::knowledge::cases {
// Split only the fixed fields used by each corpus. Input never selects a filesystem path.
class ProjectionFixture {
public:
    // Separate every replay in a new temporary project with its own write root.
    ProjectionFixture(const std::uint8_t* input, std::size_t size) {
        bytes_.reserve(size);
        for (const auto byte : std::span(input, size)) bytes_.push_back(std::bit_cast<char>(byte));
        project_.id = "demo";
        project_.root_path = lapilli::fs::to_utf8(temp_.scratch_path());
        const auto root = temp_.scratch_path() / "spec";
        std::filesystem::create_directories(root / "data");
        project_.knowledge_write_root = lapilli::fs::to_utf8(root);
    }

    // The project and each field borrow this fixture.
    [[nodiscard]] const project::Project& project_data() const& noexcept { return project_; }
    // Return a view into the owned input, leaving missing trailing fields empty.
    [[nodiscard]] std::string_view next_field() {
        constexpr std::string_view kSeparator = "\n===\n";
        const auto rest = std::string_view{bytes_}.substr(offset_);
        const auto pos = rest.find(kSeparator);
        offset_ = pos == std::string_view::npos ? bytes_.size() : offset_ + pos + kSeparator.size();
        return rest.substr(0, pos);
    }

    // Leave absent optional files missing; manifests may also be empty.
    void put(std::string_view relative, std::string_view bytes, bool required = false) const {
        if (required || !bytes.empty())
            lapilli::fs::write_file(
                temp_.scratch_path() / "spec/data" / lapilli::fs::from_utf8(relative), bytes);
    }

private:
    Directory temp_;
    project::Project project_{};
    std::string bytes_;
    std::size_t offset_ = 0;
};

// A malformed fixture can be rejected, but an internal or I/O failure is a test failure.
inline void check_rejection(const KnowledgeFailure& failure) {
    if (failure.message.empty()) std::abort();
    if (failure.code != KnowledgeError::InvalidInput &&
        failure.code != KnowledgeError::InvalidLog && failure.code != KnowledgeError::InvalidGraph)
        std::abort();
}
} // namespace anatomia::knowledge::cases
