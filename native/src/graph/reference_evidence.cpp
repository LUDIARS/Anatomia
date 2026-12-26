#include "graph/reference_evidence.hpp"

#include "graph/detail.hpp"
#include "graph/order.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <array>
#include <filesystem>
#include <map>
#include <set>
#include <string_view>
#include <utility>

namespace anatomia::graph {
namespace {
using Syntax = SourceReferenceSyntax;
using Binding = Syntax::Binding;
using Paths = std::map<std::string, const FileNode*>;

// An ambiguous or damaged inner scope prevents fallback to an outer binding.
const Binding* binding_at(const Syntax& syntax, const std::string& name, std::size_t initial) {
    std::optional<std::size_t> scope = initial;
    for (std::size_t depth = 0;
         scope && *scope < syntax.scopes.size() && depth < syntax.scopes.size(); ++depth) {
        const auto& here = syntax.scopes[*scope];
        if (here.uncertain.value_or(false)) return nullptr;
        const Binding* found = nullptr;
        for (const auto& binding : syntax.bindings) {
            if (binding.scope != *scope || binding.name != name) continue;
            if (found) return nullptr;
            found = &binding;
        }
        if (found) return found;
        scope = here.parent;
    }
    return nullptr;
}

std::string resolve_path(const std::filesystem::path& path) {
    auto result = detail::slashes(
        lapilli::fs::to_posix((std::filesystem::current_path() / path).lexically_normal()));
    if (result.size() > 1 && result.ends_with('/')) result.pop_back();
    return result;
}

// Allow script extension substitution only if all possible paths identify one file.
const FileNode* module_file(const Paths& paths, const FileNode& file, const std::string& source) {
    if (!source.starts_with('.')) return nullptr;
    const auto path = resolve_path(lapilli::fs::from_utf8(file.path).parent_path() /
                                   lapilli::fs::from_utf8(source));
    constexpr std::array kExtensions{".ts", ".tsx", ".mts", ".cts", ".js", ".jsx", ".mjs", ".cjs"};
    auto stem = path;
    for (std::string_view ext : kExtensions) {
        if (path.ends_with(ext)) stem.resize(path.size() - ext.size());
    }
    std::set<const FileNode*> candidates;
    const auto check = [&](const std::string& key) {
        auto it = paths.find(key);
        if (it != paths.end()) candidates.insert(it->second);
    };
    check(path);
    for (const auto* ext : kExtensions) {
        check(stem + ext);
        check(path + "/index" + ext);
    }
    return candidates.size() == 1 ? *candidates.begin() : nullptr;
}

// Each alias must lead to one export. Repeating a binding means a re-export cycle.
std::optional<AnchorId> target_of(const Paths& paths, const FileNode* file,
                                  const Binding* binding) {
    std::set<const Binding*> seen;
    while (binding && seen.insert(binding).second) {
        if (!binding->imported) {
            if (binding->targets.size() == 1) return binding->targets.front();
            break;
        }
        file = module_file(paths, *file, binding->imported->source);
        if (!file || !file->reference_syntax) break;
        const auto& syntax = *file->reference_syntax;
        const Syntax::Export* match = nullptr;
        for (const auto& entry : syntax.exports) {
            if (entry.name != binding->imported->name) continue;
            if (match) return std::nullopt;
            match = &entry;
        }
        if (!match) break;
        binding = binding_at(syntax, match->binding, 0);
    }
    return std::nullopt;
}

[[nodiscard]] Expected<bool, GraphError> by_location(const SourceReferenceEvidence& a,
                                                     const SourceReferenceEvidence& b) {
    const auto order = detail::compare(a.file, b.file);
    if (!order) return Unexpected{order.error()};
    if (*order != 0) return *order < 0;
    if (a.line != b.line) return b.line > a.line;
    if (a.column != b.column) return b.column > a.column;
    // call, callback-reference, constructor in locale order.
    const auto rank = [](ReferenceKind kind) {
        if (kind == ReferenceKind::Call) return 0;
        return kind == ReferenceKind::CallbackReference ? 1 : 2;
    };
    return rank(a.kind) < rank(b.kind);
}
} // namespace
Expected<std::vector<SourceReferenceEvidence>, GraphError> resolve_reference_evidence(
    std::span<const FileNode> files) {
    Paths paths;
    for (const auto& file : files) {
        // Windows converts paths to UTF-16 before the evidence can be compared.
        if (!lapilli::text::is_valid_utf8(file.path))
            return Unexpected{GraphError::InvalidEncoding};
        paths[resolve_path(lapilli::fs::from_utf8(file.path))] = &file;
    }
    std::vector<SourceReferenceEvidence> evidence;
    for (const auto& file : files) {
        if (!file.reference_syntax) continue;
        const auto& syntax = *file.reference_syntax;
        for (const auto& ref : syntax.references) {
            const auto* binding = binding_at(syntax, ref.name, ref.scope);
            auto target = target_of(paths, &file, binding);
            if (!target || target->value.empty() || target == ref.owner) continue;
            evidence.push_back({*target, ref.kind, file.path, ref.line, ref.column, ref.owner});
        }
    }
    return detail::stable_order(std::move(evidence), by_location);
}
} // namespace anatomia::graph
