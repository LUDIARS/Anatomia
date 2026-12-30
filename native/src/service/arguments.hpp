// Domain: delivery-surface
// @spec 型 / 要求を拒否する code
#pragma once

#include <portus/json.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::service {

// Limits of one text or list, counted in characters.
struct TextLimits {
    std::size_t least = 1;
    std::size_t most = 512;
};

// Reads the fields of a request. The first field that does not fit is kept as the problem, which
// names the field and never its value. Read every field, then ask for the problem.
class Arguments {
public:
    // `params` must outlive the reader. The chain context is not a field of the operation.
    explicit Arguments(const portus::Json& params) : params_(params) {}

    // A registered project id.
    [[nodiscard]] std::string project();
    [[nodiscard]] std::optional<std::string> text(const std::string& key, TextLimits limits);
    // Up to `most` different texts, at least one when the field is given.
    [[nodiscard]] std::vector<std::string> texts(const std::string& key, std::size_t most,
                                                 TextLimits limits);
    [[nodiscard]] std::int64_t integer(const std::string& key, std::int64_t least,
                                       std::int64_t most, std::int64_t fallback);
    [[nodiscard]] bool flag(const std::string& key, bool fallback);
    // State a rule between fields.
    void require(bool holds, std::string_view rule);

    // Also refuses fields that nobody asked for. Empty when the request fits.
    [[nodiscard]] std::string problem() const;

private:
    const portus::Json* take(const std::string& key);
    void reject(const std::string& key, std::string_view expected);

    const portus::Json& params_;
    std::set<std::string, std::less<>> known_{"ctx"};
    std::string problem_;
};

} // namespace anatomia::service
