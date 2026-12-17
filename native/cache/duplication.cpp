#include "duplication.hpp"
#include "record.hpp"
#include "../dag/hash.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>

namespace anatomia::cache {
namespace {
using Vector = std::vector<double>;
using std::string_view;

bool number(detail::Record& r, double& value) {
    r.space();
    auto start=r.rest.data();
    auto digit=[&] { return !r.rest.empty() && r.rest.front()>='0' && r.rest.front()<='9'; };
    auto digits=[&] {
        if (!digit()) return false;
        do {r.rest.remove_prefix(1);} while (digit());
        return true;
    };
    if (r.rest.starts_with('-')) r.rest.remove_prefix(1);
    if (r.rest.starts_with('0')) r.rest.remove_prefix(1);
    else if (!digits()) return false;
    if (r.rest.starts_with('.')) {
        r.rest.remove_prefix(1);
        if (!digits()) return false;
    }
    if (r.rest.starts_with('e') || r.rest.starts_with('E')) {
        r.rest.remove_prefix(1);
        if (r.rest.starts_with('+') || r.rest.starts_with('-')) r.rest.remove_prefix(1);
        if (!digits()) return false;
    }
    const auto result=std::from_chars(start,r.rest.data(),value);
    return result.ec==std::errc{} && result.ptr==r.rest.data() && std::isfinite(value);
}

std::optional<Vector> embedding(string_view text, string_view model, const CardStore& store) {
    const auto hash=dag::sha256_hex(text);
    if (!hash) return {};
    const auto key=dag::sha256_hex(*hash+'\0'+std::string(model)+'\0'+"1");
    if (!key) return {};
    const auto data=store(*key);
    if (!data || data->size()>65536) return {};
    detail::Record r{*data};
    std::string field;
    if (!r.take('{') || !r.text(field) || field!="vector" || !r.take(':') || !r.take('[')) return {};
    Vector v;
    do {
        double x;
        if (v.size()>=4096 || !number(r,x)) return {};
        v.push_back(x);
    } while (r.take(','));
    if (!r.take(']') || !r.take('}') || !r.end()) return {};
    return v;
}
}

std::optional<Match> duplication(string_view changed, std::span<const CardQuery> domains,
                                string_view model, const CardStore& store) {
    if (!store || changed.empty() || domains.empty() || model.empty() ||
        model.size()>256 || model.contains('\0')) return {};
    auto a=embedding(changed,model,store);
    if (!a) return {};
    std::vector<CardQuery> sorted(domains.begin(),domains.end());
    std::ranges::sort(sorted,{},&CardQuery::domain);
    Match best{"",-1};
    string_view previous;
    for (const auto& query:sorted) {
        if (query.domain==previous || query.model!=domains.front().model) return {};
        previous=query.domain;
        auto card=read_checked_card(query,store);
        if (!card) return {};
        auto b=embedding(card->embedding_text,model,store);
        if (!b || a->size()!=b->size()) return {};
        // Preserve the operation order of supply/gates/duplication.ts.
        double dot=0, na=0, nb=0;
        for (std::size_t i=0;i<a->size();++i) {
            const double x=(*a)[i], y=(*b)[i];
            dot+=x*y;
            na+=x*x;
            nb+=y*y;
        }
        const double denominator=std::sqrt(na)*std::sqrt(nb);
        if (!std::isfinite(denominator) || !std::isfinite(dot)) return {};
        const double sim=(na==0 || nb==0) ? 0 : dot/denominator;
        if (!std::isfinite(sim)) return {};
        if (best.domain.empty() || sim>best.similarity) best={query.domain,sim};
    }
    return best;
}
}
