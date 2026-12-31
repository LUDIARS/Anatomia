#include "domains/retune/json_diagnostic.hpp"

#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace anatomia::domains::retune::detail {
namespace {

// Only inspect text already rejected for syntax. Oversize and depth errors bypass this code.
// Positions, context windows and line columns are measured in UTF-16 code units.
class LocationView {
public:
    explicit LocationView(std::u16string_view text) : text_(text) {}

    std::string describe(std::string_view fallback) {
        if (text_ == u"undefined" || text_ == u"NaN" || text_ == u"Infinity" ||
            text_ == u"[object Object]") {
            return "\"" + lapilli::text::to_utf8(text_) + "\" is not valid JSON";
        }
        // A parent awaits its delimiter while its child is inspected. Never materialize values.
        std::vector<State> stack{State::Value};
        while (!stack.empty() && stack.size() <= lapilli::json::JsonLimits{}.max_depth + 1) {
            whitespace();
            const auto state = stack.back();
            stack.pop_back();
            auto message = next(state, stack);
            if (!message.empty()) return message;
        }
        whitespace();
        if (stack.empty() && pos_ < text_.size())
            return at("Unexpected non-whitespace character after JSON");
        return std::string(fallback);
    }

private:
    enum class State { Value, FirstKey, Key, EndObject, EndArray };
    std::u16string_view text_;
    std::size_t pos_ = 0;

    char16_t peek() const { return pos_ == text_.size() ? 0 : text_[pos_]; }

    bool take(char16_t expected) {
        if (peek() != expected) return false;
        ++pos_;
        return true;
    }

    void whitespace() {
        while (take(' ') || take('\n') || take('\t') || take('\r')) {}
    }

    // Count CRLF as a single line break while keeping the absolute offset unchanged.
    std::string at(std::string_view message) const {
        std::size_t line = 1;
        std::size_t column = 1;
        char16_t previous = 0;
        for (const auto ch : text_.substr(0, pos_)) {
            if (ch == '\r' || ch == '\n') {
                if (ch != '\n' || previous != '\r') ++line;
                column = 1;
            } else
                ++column;
            previous = ch;
        }
        return std::string(message) + " at position " + std::to_string(pos_) + " (line " +
               std::to_string(line) + " column " + std::to_string(column) + ")";
    }

    // V8 clips long excerpts to ten code units on either side of the unexpected token.
    std::string token() const {
        if (pos_ == text_.size()) return "Unexpected end of JSON input";
        if (digit() || peek() == '-') return at("Unexpected number in JSON");
        if (peek() == '"') return at("Unexpected string in JSON");
        constexpr std::size_t kRadius = 10;
        const bool clip = text_.size() > 2 * kRadius;
        const auto start = clip && pos_ > kRadius ? pos_ - kRadius : 0;
        const auto end = clip ? std::min(text_.size(), pos_ + kRadius) : text_.size();
        const auto excerpt = lapilli::text::to_utf8(text_.substr(start, end - start));
        return "Unexpected token '" + lapilli::text::to_utf8(text_.substr(pos_, 1)) + "', " +
               (start ? "...\"" : "\"") + excerpt + (end < text_.size() ? "\"..." : "\"") +
               " is not valid JSON";
    }

    // Locate the first malformed escape digit without decoding a replacement value.
    std::string escape() {
        if (pos_ == text_.size()) return token();
        if (take('u')) {
            constexpr std::u16string_view kHex = u"0123456789abcdefABCDEF";
            for (int i = 0; i < 4; ++i) {
                if (kHex.find(peek()) == kHex.npos) return at("Bad Unicode escape in JSON");
                ++pos_;
            }
            return {};
        }
        constexpr std::u16string_view kEscapes = u"\"\\/bfnrt";
        if (kEscapes.find(peek()) == kEscapes.npos) return at("Bad escaped character in JSON");
        ++pos_;
        return {};
    }

    // Distinguish an unclosed string from a dangling escape or a raw control character.
    std::string quoted() {
        while (pos_ < text_.size()) {
            if (take('"')) return {};
            if (peek() < 0x20) return at("Bad control character in string literal in JSON");
            if (take('\\')) {
                auto error = escape();
                if (!error.empty()) return error;
            } else
                ++pos_;
        }
        return at("Unterminated string in JSON");
    }

    bool digit() const { return peek() >= '0' && peek() <= '9'; }

    bool digits() {
        const auto start = pos_;
        while (digit()) ++pos_;
        return pos_ != start;
    }

    // Track incomplete fractions and exponents separately from leading zero errors.
    std::string number() {
        if (take('-') && !digit()) return at("No number after minus sign in JSON");
        if (take('0')) {
            if (digit()) return at("Unexpected number in JSON");
        } else
            digits();
        if (take('.') && !digits()) return at("Unterminated fractional number in JSON");
        if (take('e') || take('E')) {
            if (!take('+')) take('-');
            if (!digits()) return at("Exponent part is missing a number in JSON");
        }
        return {};
    }

    std::string literal(std::u16string_view word) {
        for (const auto ch : word) {
            if (!take(ch)) return token();
        }
        return {};
    }

    // A child leaves its enclosing delimiter on the stack until it finishes.
    std::string value(std::vector<State>& stack) {
        if (take('{'))
            stack.push_back(State::FirstKey);
        else if (take('[')) {
            whitespace();
            if (!take(']')) stack.insert(stack.end(), {State::EndArray, State::Value});
        } else if (take('"'))
            return quoted();
        else if (peek() == 'n')
            return literal(u"null");
        else if (peek() == 't')
            return literal(u"true");
        else if (peek() == 'f')
            return literal(u"false");
        else if (digit() || peek() == '-')
            return number();
        else
            return token();
        return {};
    }

    std::string property(State state, std::vector<State>& stack) {
        if (state == State::FirstKey && take('}')) return {};
        if (!take('"'))
            return at(state == State::FirstKey ? "Expected property name or '}' in JSON"
                                               : "Expected double-quoted property name in JSON");
        auto error = quoted();
        if (!error.empty()) return error;
        whitespace();
        if (!take(':')) return at("Expected ':' after property name in JSON");
        stack.insert(stack.end(), {State::EndObject, State::Value});
        return {};
    }

    // A missing comma has a different diagnostic in arrays and objects.
    std::string next(State state, std::vector<State>& stack) {
        if (state == State::Value) return value(stack);
        if (state == State::FirstKey || state == State::Key) return property(state, stack);
        const bool array = state == State::EndArray;
        if (take(array ? ']' : '}')) return {};
        if (!take(','))
            return at(array ? "Expected ',' or ']' after array element in JSON"
                            : "Expected ',' or '}' after property value in JSON");
        stack.insert(stack.end(), {state, array ? State::Value : State::Key});
        return {};
    }
};

} // namespace

std::string syntax_error(std::string_view text, std::string_view fallback) {
    const auto units = lapilli::text::to_utf16(text);
    return LocationView(units).describe(fallback);
}

} // namespace anatomia::domains::retune::detail
