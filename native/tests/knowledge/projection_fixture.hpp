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
    ProjectionFixture(const std::uint8_t* input, std::size_t size) {
        bytes_.reserve(size);
        for (const auto byte : std::span(input, size)) bytes_.push_back(std::bit_cast<char>(byte));
        rest_ = bytes_;
        project_.id = "demo";
        project_.root_path = lapilli::fs::to_utf8(temp_.scratch_path());
        const auto root = temp_.scratch_path() / "spec";
        std::filesystem::create_directories(root / "data");
        project_.knowledge_write_root = lapilli::fs::to_utf8(root);
    }

    // The project and each field borrow this fixture.
    [[nodiscard]] const project::Project& project_data() const& noexcept { return project_; }
    [[nodiscard]] std::string_view next_field() {
        constexpr std::string_view separator = "\n===\n";
        const auto pos = rest_.find(separator);
        const auto part = rest_.substr(0, pos);
        if (pos == std::string_view::npos)
            rest_ = {};
        else
            rest_.remove_prefix(pos + separator.size());
        return part;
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
    std::string_view rest_;
};

// A malformed fixture can be rejected, but an internal or I/O failure is a test failure.
inline void check_rejection(const KnowledgeFailure& failure) {
    if (failure.message.empty()) std::abort();
    if (failure.code != KnowledgeError::InvalidInput &&
        failure.code != KnowledgeError::InvalidLog && failure.code != KnowledgeError::InvalidGraph)
        std::abort();
}
} // namespace anatomia::knowledge::cases
