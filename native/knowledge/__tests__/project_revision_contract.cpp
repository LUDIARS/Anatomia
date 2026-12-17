// Test-only model. No filesystem, projection, registry or runtime adapter.
#include "../scene_read.hpp"
#include <array>
#include <cstdio>
#include <span>
#include <string_view>

namespace {
using anatomia::knowledge::Generation;
using std::string_view;

struct FileVersion {
    string_view key, content;
    bool operator==(const FileVersion&) const = default;
};

// The producer of this trusted reference must know the complete scope.
// A projection cannot supply it. All views are immutable during a check.
struct ProjectReference {
    Generation generation;
    std::span<const FileVersion> inventory;
};

struct ObservedFile {
    FileVersion version;
    string_view source_revision; // capture generation, not last edit
};

struct Capture {
    Generation opening, closing;
    std::span<const ObservedFile> files;
};

enum class Result { unavailable, match, incomplete, generation, inventory, version };

Result check(const ProjectReference& ref, const Capture& observed) {
    const auto& g=ref.generation;
    if (g.project.empty() || g.head.empty() || g.source_revision.empty() ||
        g.definition_fingerprint.empty() || !g.schema || !g.generator || !g.projection ||
        ref.inventory.empty()) return Result::incomplete;
    if (observed.opening!=g || observed.closing!=g) return Result::generation;
    if (observed.files.size()!=ref.inventory.size()) return Result::inventory;
    string_view previous;
    for (std::size_t i=0;i<ref.inventory.size();++i) {
        const auto& expected=ref.inventory[i];
        const auto& actual=observed.files[i];
        if (expected.key<=previous || expected.content.empty()) return Result::incomplete;
        if (actual.version.key!=expected.key) return Result::inventory;
        if (actual.source_revision!=g.source_revision) return Result::generation;
        if (actual.version!=expected) return Result::version;
        previous=expected.key;
    }
    return Result::match;
}

// The declared scope is independent of both lists and the display selection.
struct Scope {
    Generation generation;
    std::span<const string_view> keys;
};

Result check_supply(const Scope& scope, const ProjectReference& supplied, const Capture& observed) {
    if (scope.generation!=supplied.generation || scope.keys.empty() ||
        scope.keys.size()!=supplied.inventory.size()) return Result::unavailable;
    for (std::size_t i=0;i<scope.keys.size();++i)
        if (scope.keys[i]!=supplied.inventory[i].key) return Result::unavailable;
    return check(supplied,observed);
}

// Synthetic supplier only. Epoch zero denotes unavailable evidence.
// Every update, including restoration, advances a non-reused epoch.
struct Supplier {
    std::array<ObservedFile,3> files;
    unsigned epoch=1;

    void update_actions(string_view content) {
        files[0].version.content=content;
        if (epoch) ++epoch; // overflow permanently invalidates this supplier
    }

    Result finish(unsigned opening, const Scope& scope, const ProjectReference& ref,
                  const Capture& captured) const {
        const auto result=check_supply(scope,ref,captured);
        if (!opening || !epoch) return Result::unavailable;
        if (opening!=epoch) return Result::generation;
        return result;
    }
};
}

int main() {
    // Same three normalized keys as the pair fixture. Only page and panel
    // have direct entries. The check receives no display selection.
    const Generation g{"demo","head-2","rev-2","definition-2",1,1,1};
    const std::array<FileVersion,3> inventory{{
        {"ui/actions.ts","actions-v2"}, {"ui/page.ts","page-v1"}, {"ui/panel.ts","panel-v1"}}};
    const ProjectReference ref{g,inventory};
    const std::array<ObservedFile,3> current{{
        {{"ui/actions.ts","actions-v2"},"rev-2"},
        {{"ui/page.ts","page-v1"},"rev-2"},
        {{"ui/panel.ts","panel-v1"},"rev-2"}}};
    auto files=current;
    Capture snapshot{g,g,files};
    int passed=0, failed=0;
    auto expect=[&](const char* label,Result result,const ProjectReference& reference,const Capture& input) {
        const bool ok=check(reference,input)==result;
        std::printf("%s %s\n",ok?"PASS":"FAIL",label);
        if (ok) ++passed; else ++failed;
    };
    expect("same generation accepted",Result::match,ref,snapshot);
    files[0].version.content="actions-v1";
    expect("non-entry content changed under same revision rejected",Result::version,ref,snapshot);
    files=current;
    files[0].source_revision="rev-1";
    expect("non-entry older generation with equal content rejected",Result::generation,ref,snapshot);
    files=current;
    expect("display-only subset rejected",Result::inventory,ref,{g,g,snapshot.files.subspan(1)});
    auto extra=inventory;
    extra[0].key="ui/other.ts";
    expect("same count substitution rejected",Result::inventory,{g,extra},snapshot);
    files[1]=files[0];
    expect("duplicate observation rejected",Result::inventory,ref,snapshot);
    auto repeated=inventory;
    repeated[1]=repeated[0];
    expect("duplicates in both lists rejected",Result::incomplete,{g,repeated},snapshot);
    files=current;
    expect("no inventory rejected",Result::incomplete,{g,{}},{g,g,{}});
    snapshot.opening.project="other";
    expect("wrong project rejected",Result::generation,ref,snapshot);
    snapshot.opening=g;
    snapshot.closing.head="head-3";
    expect("head changed during capture rejected",Result::generation,ref,snapshot);
    snapshot.closing=g;
    ++snapshot.closing.projection;
    expect("projection schema changed rejected",Result::generation,ref,snapshot);
    snapshot.closing=g;
    expect("restored complete capture accepted",Result::match,ref,snapshot);
    // Pair fixture. The two shortened lists agree without the supplier gate.
    constexpr std::array<string_view,3> keys{"ui/actions.ts","ui/page.ts","ui/panel.ts"};
    const Scope scope{g,keys};
    const ProjectReference shortened{g,ref.inventory.subspan(1)};
    const Capture visible{g,g,snapshot.files.subspan(1)};
    const bool complete=check_supply(scope,ref,snapshot)==Result::match;
    const bool agree=check(shortened,visible)==Result::match;
    const bool refused=check_supply(scope,shortened,visible)==Result::unavailable;
    const bool ok=complete && agree && refused;
    std::printf("%s supply full accepted=%d shortened agree=%d shortened refused=%d\n",
                ok?"PASS":"FAIL",complete,agree,refused);
    if (ok) ++passed; else ++failed;
    auto verify=[&](const char* label,bool valid) {
        std::printf("%s %s\n",valid?"PASS":"FAIL",label);
        if (valid) ++passed; else ++failed;
    };
    Supplier supplier{current};
    const auto opening=supplier.epoch;
    const auto stable=supplier.files;
    verify("stable acquisition accepted",
           supplier.finish(opening,scope,ref,{g,g,stable})==Result::match);
    const auto start=supplier.epoch;
    supplier.update_actions("actions-v1");
    const bool changed=supplier.files[0].version!=current[0].version;
    supplier.update_actions(current[0].version.content);
    const auto restored=supplier.files;
    const Capture after{g,g,restored};
    verify("A-B-A matches metadata but invalidates acquisition",
           changed && check_supply(scope,ref,after)==Result::match &&
           supplier.finish(start,scope,ref,after)==Result::generation);
    const auto retry=supplier.epoch;
    const auto fresh=supplier.files;
    verify("new stable acquisition after restoration accepted",
           supplier.finish(retry,scope,ref,{g,g,fresh})==Result::match);
    const Supplier unknown{current,0};
    verify("missing epoch evidence rejected",
           unknown.finish(unknown.epoch,scope,ref,after)==Result::unavailable);
    std::printf("%d passed, %d failed\n",passed,failed);
    return failed!=0;
}
