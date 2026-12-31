// Domain: delivery-surface
// @spec code.graph.select / code.symbol.search
#include "service/symbol_text.hpp"

#include "common/js/text.hpp"

#include <lapilli/text.hpp>

#include <utility>

namespace anatomia::service {

std::string_view kind_name(NodeKind kind) {
    switch (kind) {
        case NodeKind::Function: return "function";
        case NodeKind::Method: return "method";
        case NodeKind::Class: return "class";
        case NodeKind::Module: return "module";
        case NodeKind::File: break;
    }
    return "file";
}

std::string lower(std::string_view text) {
    auto out = js::to_lower(text);
    return out ? std::move(*out) : lapilli::text::ascii_lower(text);
}

Terms::Terms(const std::vector<std::string>& terms) {
    terms_.reserve(terms.size());
    for (const auto& term : terms) terms_.push_back(lower(term));
}

std::vector<std::size_t> Terms::in(std::string_view name, std::string_view path) const {
    std::vector<std::size_t> out;
    if (terms_.empty()) return out;
    const auto lower_name = lower(name);
    const auto lower_path = lower(path);
    for (std::size_t i = 0; i < terms_.size(); ++i) {
        if (lower_name.contains(terms_[i]) || lower_path.contains(terms_[i])) out.push_back(i);
    }
    return out;
}

} // namespace anatomia::service
