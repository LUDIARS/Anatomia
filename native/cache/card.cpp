#include "card.hpp"
#include "../dag/hash.hpp"
#include <algorithm>

namespace anatomia::cache {
namespace {
using std::string;
using std::string_view;

bool plain(string_view value) {
    for (unsigned char c : value)
        if (c < 32 || c >= 127 || c == '"' || c == '\\') return false;
    return true;
}

struct Record {
    string_view rest;
    bool take(string_view token) {
        if (!rest.starts_with(token)) return false;
        rest.remove_prefix(token.size());
        return true;
    }
    bool text(bool required = false, string* output = nullptr) {
        if (!take("\"")) return false;
        const auto n = rest.find('"');
        if (n == string_view::npos || (required && !n) || !plain(rest.substr(0,n))) return false;
        if (output) {
            if (!output->empty()) *output += '\n';
            output->append(rest.substr(0,n));
        }
        rest.remove_prefix(n+1);
        return true;
    }
    bool list(string* output = nullptr) {
        if (!take("[")) return false;
        if (take("]")) return true;
        do { if (!text(false,output)) return false; } while (take(","));
        return take("]");
    }
};

bool matches(string_view bytes, const CardQuery& query, const string& key, string& output) {
    Record r{bytes};
    if (!r.take(R"({"domain":")") || !r.take(query.domain) ||
        !r.take(R"(","summary":)") || !r.text(true,&output) ||
        !r.take(R"(,"rules":)") || !r.list(&output) || !r.take(R"(,"keyAnchors":[)")) return false;
    auto anchors = query.anchors;
    std::sort(anchors.begin(),anchors.end());
    for (std::size_t i=0; i<anchors.size(); ++i) {
        if ((i && !r.take(",")) || !r.take("\"") || !r.take(anchors[i]) || !r.take("\"")) return false;
    }
    return r.take(R"(],"specRefs":)") && r.list() && r.take(R"(,"complexity":")") &&
           (r.take("low") || r.take("medium") || r.take("high")) &&
           r.take(R"(","cacheKey":")") && r.take(key) && r.take("\"}") && r.rest.empty();
}
}

CardBytes card_key(const CardQuery& q) {
    if (q.domain.empty() || q.domain.size()>256 || !plain(q.domain) ||
        q.model.empty() || q.model.size()>256 || !plain(q.model) ||
        q.anchors.empty() || q.anchors.size()>4096)
        return std::unexpected(CardError::invalid_query);
    for (const auto& id : q.anchors)
        if (id.size()!=16 || id.find_first_not_of("0123456789abcdef")!=string::npos)
            return std::unexpected(CardError::invalid_query);
    auto anchors = q.anchors;
    std::sort(anchors.begin(),anchors.end());
    string joined;
    for (const auto& id : anchors) {
        if (!joined.empty()) joined += '\n';
        joined += id;
    }
    const auto merkle = dag::sha256_hex(joined);
    if (!merkle) return std::unexpected(CardError::digest_failed);
    // versionedKey uses actual NUL separators, including the one within contentKey.
    string input = q.domain + '\0' + *merkle + '\0' + q.model + '\0';
    input += card_prompt_version;
    const auto key = dag::sha256_hex(input);
    if (!key) return std::unexpected(CardError::digest_failed);
    return *key;
}

std::expected<CheckedCard,CardError> read_checked_card(const CardQuery& query, const CardStore& store) {
    auto key = card_key(query);
    if (!key) return std::unexpected(key.error());
    if (!store) return std::unexpected(CardError::miss);
    auto bytes = store(*key);
    if (!bytes) return std::unexpected(bytes.error());
    string output;
    if (bytes->size()>65536 || !matches(*bytes,query,*key,output))
        return std::unexpected(CardError::unsupported_record);
    return CheckedCard{std::move(*bytes),std::move(output)};
}

CardBytes read_card(const CardQuery& query, const CardStore& store) {
    auto checked = read_checked_card(query,store);
    if (!checked) return std::unexpected(checked.error());
    return std::move(checked->bytes);
}
}
