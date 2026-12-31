#pragma once
#include "common/js/regex.hpp"
#include "map/types.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
inline constexpr std::string_view kContentSourcesRel = "spec/domains/content-sources.json";
inline constexpr std::string_view kSpecFeatureRel = "spec/feature";

// Where the display name of a content entry is read from. A directory name is the last resort
// for content without a name of its own. It is normalized and never translated.
enum class ContentNameSource : std::uint8_t { ManifestTitle, Heading, FrontmatterTitle, Dirname };

// One declared glob. A trailing slash selects directories only.
struct ContentSourceRule {
    std::string glob;
    ContentNameSource name_from{};
};

// A missing declaration has neither rules nor an error. A malformed one is reported.
struct ContentSources {
    std::optional<std::vector<ContentSourceRule>> rules;
    std::optional<std::string> error;
};

// A named directory or file with the Markdown document the name was read from.
struct ContentEntry {
    std::string name;
    std::string path;
    std::optional<std::string> spec;
};

// Read and validate the declaration without echoing values from the repository.
[[nodiscard]] MapResult<ContentSources> load_content_sources(std::string_view repo_path) noexcept;
// Resolve the rules to entries in declaration order, one per spec document.
[[nodiscard]] MapResult<std::vector<ContentEntry>> collect_content_entries(
    std::string_view repo_path, std::span<const ContentSourceRule> rules) noexcept;
// The files that participate in source-key invalidation, including matched directory names.
[[nodiscard]] MapResult<std::vector<std::string>> collect_content_source_files(
    std::string_view repo_path, std::span<const ContentSourceRule> rules) noexcept;
// The first level-one heading without its Markdown decoration.
[[nodiscard]] MapResult<std::optional<std::string>> heading_of(std::string_view markdown) noexcept;
// The title of a leading YAML frontmatter block.
[[nodiscard]] MapResult<std::optional<std::string>> frontmatter_title_of(
    std::string_view markdown) noexcept;
// "**" spans separators and "*" does not. Everything else is literal.
[[nodiscard]] MapResult<js::Regex> glob_to_regexp(std::string_view glob) noexcept;
} // namespace anatomia::map
