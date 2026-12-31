#include "web/focused_testing_input.hpp"

#include "domains/focused_testing/json.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

namespace anatomia::web {
namespace {
using domains::focused_testing::DomainFocusPolicy;
using domains::focused_testing::FocusPriority;
using domains::focused_testing::FocusRisk;
using domains::focused_testing::kPriorityNames;
using domains::focused_testing::kRiskNames;
using domains::focused_testing::VariableFocusPolicy;
using lapilli::Json;

std::string indexed(const std::string& path, std::size_t index) {
    return path + "[" + std::to_string(index) + "]";
}

const Json* member(const Json& object, std::string_view name) {
    const auto found = object.find(name);
    return found == object.end() ? nullptr : &*found;
}

// Reads in Node's order and keeps the first problem. Later reads return empty values.
class PolicyReader {
public:
    std::optional<std::string> error;

    std::vector<DomainFocusPolicy> read(const Json& value) {
        if (!object(value, "focusedTesting")) return {};
        const auto* domains = member(value, "domains");
        const std::string path = "focusedTesting.domains";
        if (!domains || !domains->is_array() || domains->empty()) {
            fail(path + " must be a non-empty array");
            return {};
        }
        if (domains->size() > 20) {
            fail(path + " must contain at most 20 entries");
            return {};
        }
        std::vector<DomainFocusPolicy> result;
        std::set<std::string> seen;
        for (std::size_t i = 0; i < domains->size() && !error; ++i) {
            result.push_back(policy(domains->at(i), indexed(path, i), seen));
        }
        return result;
    }

private:
    void fail(std::string message) {
        if (!error) error = std::move(message);
    }

    bool object(const Json& value, const std::string& path) {
        if (value.is_object()) return true;
        fail(path + " must be an object");
        return false;
    }

    std::string text(const Json* value, const std::string& path) {
        auto result = value && value->is_string()
                          ? lapilli::text::js_trim(value->get<std::string>())
                          : std::string{};
        if (result.empty()) fail(path + " must be a non-empty string");
        return result;
    }

    FocusPriority priority(const Json* value, const std::string& path) {
        const auto name = text(value, path);
        const auto found = std::ranges::find(kPriorityNames, name);
        if (found != kPriorityNames.end())
            return static_cast<FocusPriority>(found - kPriorityNames.begin());
        fail(path + " must be one of critical, high, medium, low");
        return FocusPriority::Low;
    }

    // A missing list is empty.
    const Json* list(const Json* value, const std::string& path) {
        static const Json kEmpty = Json::array();
        if (!value) return &kEmpty;
        if (value->is_array()) return value;
        fail(path + " must be an array");
        return &kEmpty;
    }

    std::vector<FocusRisk> risks(const Json* value, const std::string& path) {
        std::vector<std::string> names;
        const auto* rows = list(value, path);
        for (std::size_t i = 0; i < rows->size(); ++i)
            names.push_back(text(&rows->at(i), indexed(path, i)));
        std::vector<FocusRisk> result;
        for (const auto& name : names) {
            const auto found = std::ranges::find(kRiskNames, name);
            if (found == kRiskNames.end()) {
                fail(path + " contains unsupported risk \"" + name + "\"");
                return {};
            }
            const auto risk = static_cast<FocusRisk>(found - kRiskNames.begin());
            if (std::ranges::find(result, risk) == result.end()) result.push_back(risk);
        }
        return result;
    }

    std::vector<VariableFocusPolicy> variables(const Json* value, const std::string& path) {
        const auto* rows = list(value, path);
        if (rows->size() > 50) {
            fail(path + " must contain at most 50 entries");
            return {};
        }
        std::vector<VariableFocusPolicy> result;
        for (std::size_t i = 0; i < rows->size(); ++i) {
            const auto name = indexed(path, i);
            const auto& row = rows->at(i);
            if (!object(row, name)) return {};
            auto pattern = text(member(row, "pattern"), name + ".pattern");
            result.push_back(
                {std::move(pattern), priority(member(row, "priority"), name + ".priority")});
        }
        return result;
    }

    DomainFocusPolicy policy(const Json& row, const std::string& path,
                             std::set<std::string>& seen) {
        DomainFocusPolicy result{};
        if (!object(row, path)) return result;
        result.domain = text(member(row, "domain"), path + ".domain");
        if (!seen.insert(result.domain).second)
            fail("duplicate focusedTesting domain \"" + result.domain + "\"");
        if (const auto* rationale = member(row, "rationale"))
            result.rationale = text(rationale, path + ".rationale");
        result.priority = priority(member(row, "priority"), path + ".priority");
        result.risks = risks(member(row, "risks"), path + ".risks");
        result.variables = variables(member(row, "variables"), path + ".variables");
        return result;
    }
};
} // namespace

Expected<std::vector<DomainFocusPolicy>, std::string> parse_focused_testing_input(
    const Json& value) {
    PolicyReader reader;
    auto policies = reader.read(value);
    if (reader.error) return Unexpected(std::move(*reader.error));
    return policies;
}

} // namespace anatomia::web
