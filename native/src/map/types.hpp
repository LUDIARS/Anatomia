#pragma once
#include "common/expected.hpp"

#include <lapilli/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
inline constexpr std::string_view kDomainMapVersion = "domain-map-v2";

// Identity key for insertion-ordered JS collections. Comparing length first
// avoids libstdc++ 13 subtracting unequal unsigned lengths for prefix keys.
// The tree lookup order never determines iteration order.
struct TextKey {
    std::string text;
    [[nodiscard]] bool operator<(const TextKey& other) const noexcept {
        if (text.size() != other.text.size()) return text.size() < other.text.size();
        return text < other.text;
    }
    bool operator==(const TextKey& other) const = default;
};

// The enum order is the secondary sort key from map/search.ts.
enum class DomainMapKind : std::uint8_t {
    Content,
    CoreDomain,
    Spec,
    Scene,
    Service,
    ProgramDomain
};
enum class DomainMapLinkKind : std::uint8_t { Service, Project };
// Stable wire spelling of the map kind.
[[nodiscard]] std::string_view to_string(DomainMapKind kind) noexcept;

// One related project or service with the evidence for the link.
struct DomainMapLink {
    std::string project;
    DomainMapLinkKind kind{};
    std::string name;
    std::string via;
    // Order of properties in a prepared JS object. Empty for new records.
    std::vector<std::string> source_keys{};
};

// One declaration with its aliases, domain ownership and locations.
struct DomainMapRecord {
    std::string project;
    DomainMapKind kind{};
    std::string name;
    std::vector<std::string> aliases;
    std::optional<std::string> core_domain;
    std::vector<std::string> program_domains;
    std::vector<std::string> paths;
    std::optional<std::string> spec;
    std::vector<DomainMapLink> links;
    std::string description;
    // Order of properties in a prepared JS object. Empty for new records.
    std::vector<std::string> source_keys{};
};

// A versioned project artifact and the two keys that determine freshness.
struct ProjectDomainMap {
    std::string version{kDomainMapVersion};
    std::string project;
    std::string built_at;
    std::string source_key;
    std::string roster_key;
    std::vector<DomainMapRecord> records;
    std::vector<std::string> notes;
};

// Each hit owns its record, even after the bundle used for lookup is released.
struct DomainMapHit : DomainMapRecord {
    double score{};
    std::vector<std::string> matched;
};

enum class MapErrorCode : std::uint8_t { Input, CacheMiss, Lookup, ResourceLimit };
// A lookup failure or a request to rebuild the prepared artifact.
struct MapError {
    MapErrorCode code;
    std::string message;
};
template <class T>
using MapResult = Expected<T, MapError>;
// Encode the current field values in the order retained by the Node object spread.
[[nodiscard]] MapResult<lapilli::Json> encode_record(const DomainMapRecord& record) noexcept;
// Encode a whole project map in the order of the prepared artifact.
[[nodiscard]] MapResult<lapilli::Json> encode_project_map(const ProjectDomainMap& project) noexcept;
// Append score and matched after all original record fields.
[[nodiscard]] MapResult<lapilli::Json> encode_hit(const DomainMapHit& hit) noexcept;
} // namespace anatomia::map
