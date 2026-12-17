#include "record.hpp"
#include <set>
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

bool matches(string_view bytes, const CardQuery& query, const string& key, string& output) {
    detail::Record r{bytes};
    std::set<string> seen;
    std::vector<string> rules, anchors;
    if (!r.take('{')) return false;
    do {
        string field;
        if (!r.text(field) || !seen.insert(field).second || !r.take(':')) return false;
        if (field=="rules" || field=="keyAnchors" || field=="specRefs") {
            if (!r.take('[')) return false;
            if (!r.take(']')) {
                do {
                    string item;
                    if (!r.text(item)) return false;
                    if (field=="rules") rules.push_back(std::move(item));
                    if (field=="keyAnchors") anchors.push_back(std::move(item));
                } while (r.take(','));
                if (!r.take(']')) return false;
            }
        } else {
            string value;
            if (!r.text(value)) return false;
            if (field=="summary") output=std::move(value);
            else if (field=="domain") { if (value!=query.domain) return false; }
            else if (field=="cacheKey") { if (value!=key) return false; }
            else if (field=="complexity") {
                if (value!="low" && value!="medium" && value!="high") return false;
            } else return false;
        }
    } while (r.take(','));
    auto expected=query.anchors;
    std::sort(expected.begin(),expected.end());
    if (!r.take('}') || !r.end() || seen.size()!=7 || output.empty() || anchors!=expected) return false;
    for (const auto& rule:rules) { output+='\n'; output+=rule; }
    return true;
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
