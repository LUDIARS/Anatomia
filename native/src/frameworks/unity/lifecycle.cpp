#include "frameworks/unity/lifecycle.hpp"

#include "project/profile.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <tuple>

namespace anatomia::frameworks::unity {
namespace {
using Phase = UnityLifecyclePhase;
struct RuleView {
    std::string_view name;
    Phase phase;
    std::size_t minimum;
    std::size_t maximum;
    std::string_view type;
};
constexpr RuleView kEvents[] = {
    {"Awake", Phase::Initialization, 0, 0, ""},
    {"OnEnable", Phase::Initialization, 0, 0, ""},
    {"Start", Phase::Initialization, 0, 0, ""},
    {"Reset", Phase::Editor, 0, 0, ""},
    {"OnValidate", Phase::Editor, 0, 0, ""},
    {"OnApplicationFocus", Phase::Focus, 1, 1, ""},
    {"OnApplicationPause", Phase::Focus, 1, 1, ""},
    {"FixedUpdate", Phase::Physics, 0, 0, ""},
    {"OnCollisionEnter", Phase::Physics, 0, 1, "Collision"},
    {"OnCollisionEnter2D", Phase::Physics, 0, 1, "Collision2D"},
    {"OnCollisionExit", Phase::Physics, 0, 1, "Collision"},
    {"OnCollisionExit2D", Phase::Physics, 0, 1, "Collision2D"},
    {"OnCollisionStay", Phase::Physics, 0, 1, "Collision"},
    {"OnCollisionStay2D", Phase::Physics, 0, 1, "Collision2D"},
    {"OnControllerColliderHit", Phase::Physics, 1, 1, "ControllerColliderHit"},
    {"OnJointBreak", Phase::Physics, 1, 1, ""},
    {"OnJointBreak2D", Phase::Physics, 1, 1, "Joint2D"},
    {"OnTriggerEnter", Phase::Physics, 1, 1, "Collider"},
    {"OnTriggerEnter2D", Phase::Physics, 1, 1, "Collider2D"},
    {"OnTriggerExit", Phase::Physics, 1, 1, "Collider"},
    {"OnTriggerExit2D", Phase::Physics, 1, 1, "Collider2D"},
    {"OnTriggerStay", Phase::Physics, 1, 1, "Collider"},
    {"OnTriggerStay2D", Phase::Physics, 1, 1, "Collider2D"},
    {"Update", Phase::Update, 0, 0, ""},
    {"LateUpdate", Phase::Update, 0, 0, ""},
    {"OnAnimatorMove", Phase::Animation, 0, 0, ""},
    {"OnAnimatorIK", Phase::Animation, 1, 1, ""},
    {"OnPreCull", Phase::Rendering, 0, 0, ""},
    {"OnBecameVisible", Phase::Rendering, 0, 0, ""},
    {"OnBecameInvisible", Phase::Rendering, 0, 0, ""},
    {"OnWillRenderObject", Phase::Rendering, 0, 0, ""},
    {"OnPreRender", Phase::Rendering, 0, 0, ""},
    {"OnRenderObject", Phase::Rendering, 0, 0, ""},
    {"OnPostRender", Phase::Rendering, 0, 0, ""},
    {"OnGUI", Phase::Rendering, 0, 0, ""},
    {"OnDrawGizmos", Phase::Rendering, 0, 0, ""},
    {"OnDrawGizmosSelected", Phase::Rendering, 0, 0, ""},
    {"OnDestroy", Phase::Teardown, 0, 0, ""},
    {"OnApplicationQuit", Phase::Teardown, 0, 0, ""},
    {"OnDisable", Phase::Teardown, 0, 0, ""},
    {"OnRenderImage", Phase::Rendering, 2, 2, "RenderTexture"},
};

const RuleView* rule_for(std::string_view name) {
    const auto* found = std::ranges::find(kEvents, name, &RuleView::name);
    return found == std::end(kEvents) ? nullptr : found;
}

// The static token must be bounded by ECMAScript whitespace or a string boundary.
bool is_static(std::string_view signature) {
    constexpr std::string_view kWord = "static";
    for (auto at = signature.find(kWord); at != std::string_view::npos;
         at = signature.find(kWord, at + kWord.size())) {
        const auto end = at + kWord.size();
        const auto prefix = signature.substr(0, at);
        const auto suffix = signature.substr(end);
        if ((prefix.empty() || lapilli::text::js_trim_end(prefix).size() != prefix.size()) &&
            (suffix.empty() || lapilli::text::js_trim_start(suffix).size() != suffix.size()))
            return true;
    }
    return false;
}
bool supported(const FunctionNode& fn, const RuleView& rule) {
    const auto count = fn.params ? fn.params->size() : 0;
    if (count < rule.minimum || count > rule.maximum || is_static(fn.signature)) return false;
    if (!fn.params) return true;
    return std::ranges::all_of(*fn.params, [&](const ParamInfo& param) {
        return rule.type.empty() ? !param.type : param.type == rule.type;
    });
}

auto position(const SourcePosition& point) { return std::pair{point.line, point.column}; }
bool contains(const TypeDecl& declaration, const FunctionNode& fn) {
    const auto& range = declaration.source_range;
    const auto start = position(fn.source_range.start);
    return range && range->file_path == fn.source_range.file_path &&
           position(range->start) <= start && start <= position(range->end);
}
using Declarations = std::map<std::string, std::vector<const TypeDecl*>>;

const TypeDecl* resolve(const Declarations& decls, const std::string& name, const std::string& file,
                        const FunctionNode* fn = nullptr) {
    const auto group = decls.find(name);
    if (group == decls.end()) return nullptr;
    const auto& all = group->second;
    if (all.size() == 1) return all.front();
    std::vector<const TypeDecl*> in_file;
    std::vector<const TypeDecl*> owners;
    for (const auto* type : all) {
        if (fn && contains(*type, *fn)) owners.push_back(type);
        if (type->file_path == file) in_file.push_back(type);
    }
    if (owners.size() == 1) return owners.front();
    return in_file.size() == 1 ? in_file.front() : nullptr;
}

using Key =
    std::tuple<std::string, std::string, std::optional<std::pair<std::size_t, std::size_t>>>;
Key identity(const TypeDecl& type) {
    Key key{type.file_path, type.name, std::nullopt};
    if (type.source_range) std::get<2>(key) = position(type.source_range->start);
    return key;
}

// DFS with an explicit stack so arbitrary user-defined inheritance depth is safe.
bool derives(const TypeDecl& owner, const Declarations& decls, std::map<Key, bool>& memo) {
    struct Visit {
        const TypeDecl* type;
        std::size_t next;
    };
    std::vector<Visit> pending{{&owner, 0}};
    std::set<Key> visiting{identity(owner)};
    bool found = false;
    while (!pending.empty()) {
        auto& current = pending.back();
        const auto& type = *current.type;
        const auto key = identity(type);
        if (memo.contains(key)) found = memo.at(key);
        if (found || memo.contains(key) || current.next == type.bases.size()) {
            memo[key] = found;
            visiting.erase(key);
            pending.pop_back();
            continue;
        }
        const auto& base = type.bases.at(current.next++);
        if (base == "MonoBehaviour") {
            found = true;
            continue;
        }
        const auto* parent = resolve(decls, base, type.file_path);
        if (parent && visiting.insert(identity(*parent)).second) pending.push_back({parent, 0});
    }
    return found;
}
} // namespace

std::optional<UnityLifecyclePhase> unity_lifecycle_phase(std::string_view name) {
    const auto* rule = rule_for(name);
    if (!rule) return std::nullopt;
    return rule->phase;
}

lapilli::OrderedMap<AnchorId, UnityLifecycleMatch> resolve_unity_lifecycle_functions(
    const UnityLifecycleInput& input) {
    lapilli::OrderedMap<AnchorId, UnityLifecycleMatch> out;
    if (!input.project_profile || input.project_profile->kind != project::ProjectKind::Unity)
        return out;
    Declarations declarations;
    for (const auto& file : input.files) {
        if (!file.types) continue;
        for (const auto& type : *file.types) declarations[type.name].push_back(&type);
    }
    std::map<Key, bool> memo;
    for (const auto& fn : input.functions) {
        if (!fn.id || fn.id->value.empty() || !fn.enclosing_type || fn.enclosing_type->empty())
            continue;
        const auto* rule = rule_for(fn.name);
        if (!rule || !supported(fn, *rule)) continue;
        const auto* owner =
            resolve(declarations, *fn.enclosing_type, fn.source_range.file_path, &fn);
        if (owner && derives(*owner, declarations, memo)) {
            out.set(*fn.id, {*fn.id, fn.name, rule->phase, *fn.enclosing_type});
        }
    }
    return out;
}

std::string_view phase_name(UnityLifecyclePhase phase) {
    constexpr std::array<std::string_view, 8> kPhases{"initialization", "editor",  "focus",
                                                      "physics",        "update",  "animation",
                                                      "rendering",      "teardown"};
    return kPhases.at(static_cast<std::size_t>(phase));
}
} // namespace anatomia::frameworks::unity
