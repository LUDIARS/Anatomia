#include "integral/scene.hpp"

#include "dynamic/phase/signature.hpp"
#include "dynamic/viz/trace_source.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <set>
#include <utility>

namespace anatomia::integral {
const std::vector<SceneRef>& SceneModel::scenes() const { return scenes_; }
std::vector<SceneRef> SceneModel::scenes_for_domain(const std::string& domain) const {
    std::vector<SceneRef> out;
    if (const auto* indexes = by_domain_.get(domain)) {
        for (auto index : *indexes) out.push_back(scenes_.at(index));
    }
    return out;
}
const SceneRef* SceneModel::scene_by_id(const std::string& id) const {
    const auto* index = by_id_.get(id);
    return index ? &scenes_.at(*index) : nullptr;
}
SceneModel create_scene_model(std::vector<SceneRef> scenes) {
    SceneModel result;
    result.scenes_ = std::move(scenes);
    for (std::size_t index = 0; index < result.scenes_.size(); ++index) {
        const auto& scene = result.scenes_.at(index);
        result.by_id_.set(scene.id, index);
        for (const auto& domain : scene.domains) {
            if (auto* list = result.by_domain_.get(domain))
                list->push_back(index);
            else
                result.by_domain_.set(domain, {index});
        }
    }
    return result;
}
SceneModel empty_scene_model() { return create_scene_model({}); }

std::vector<SceneRef> scenes_from_phase_signatures(
    std::span<const dynamic::PhaseSignature> signatures) {
    std::vector<SceneRef> out;
    std::set<std::string> ids;
    for (const auto& sig : signatures) {
        if (!ids.insert(sig.id).second) continue;
        const std::set<std::string, lapilli::text::JsLess> unique(sig.domains.begin(),
                                                                  sig.domains.end());
        SceneRef scene{sig.id, std::nullopt, {unique.begin(), unique.end()}};
        if (sig.hot_domain && !sig.hot_domain->empty()) scene.label = "phase:" + *sig.hot_domain;
        out.push_back(std::move(scene));
    }
    std::ranges::sort(out, lapilli::text::JsLess{}, &SceneRef::id);
    return out;
}

Expected<std::vector<SceneRef>, dynamic::TraceError> scenes_from_trace(
    const dynamic::TraceSource& trace, double window_n) {
    std::vector<dynamic::PhaseSignature> signatures;
    for (const auto& frame : trace.recent_frames(window_n)) {
        auto sig = dynamic::frame_signature(frame);
        if (!sig) return Unexpected{sig.error()};
        signatures.push_back(std::move(*sig));
    }
    return scenes_from_phase_signatures(signatures);
}
Expected<SceneModel, dynamic::TraceError> scene_model_from_trace(const dynamic::TraceSource& trace,
                                                                 double window_n) {
    auto scenes = scenes_from_trace(trace, window_n);
    if (!scenes) return Unexpected{scenes.error()};
    return create_scene_model(std::move(*scenes));
}
} // namespace anatomia::integral
