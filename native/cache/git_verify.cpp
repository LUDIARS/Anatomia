#include "git_verify.hpp"
#include <algorithm>
#include <cmath>
#include <set>

namespace anatomia::cache {
namespace {
using std::string;
using std::string_view;

// Sort raw strings before JSON escaping, as in core.ts mergeVerdicts.
// Accepted names, domains and messages are ASCII.
struct Issues {
    std::set<string> ids, suggestions;
    void add(const dag::TranslationUnit& functions,const string& message) {
        for (const auto& fn:functions) ids.insert(fn.anchors.id);
        suggestions.insert(message);
    }
    string json() const {
        string result=R"("anchors":[)";
        bool first=true;
        for (const auto& id:ids) {
            if (!first) result+=',';
            first=false;
            result+='"'+id+'"';
        }
        result+=R"(],"suggestion":)";
        if (suggestions.empty()) return result+"null";
        result+='"';
        first=true;
        for (const auto& message:suggestions) {
            if (!first) result+="\\n";
            first=false;
            for (char ch:message) {
                if (ch=='\n') result+="\\n";
                else {
                    if (ch=='"' || ch=='\\') result+='\\';
                    result+=ch;
                }
            }
        }
        return result+'"';
    }
};

struct Verdict {
    Issues duplication, linkage, overall;
    std::size_t files=0;

    void include(const dag::TranslationUnit& functions,const cache::Match& match,bool test_file) {
        ++files;
        string advice;
        if (match.blocked()) {
            const string warning="New code is "+std::to_string(std::lround(match.similarity*100))+
                "% similar to existing domain \""+match.domain+
                "\" (threshold 85%). Extend the existing domain instead of reimplementing it.";
            duplication.add(functions,warning);
            advice="[BLOCK duplication] "+warning;
        }
        if (!test_file) {
            std::vector<string> labels;
            for (const auto& fn:functions)
                labels.push_back("  - "+fn.normalized.name+" [anchor="+fn.anchors.id+"]");
            std::ranges::sort(labels);
            string orphan="Orphan code (no spec link). Link to a spec clause via @implements SPEC-xxx or add a spec clause:";
            for (const auto& label:labels) orphan+="\n"+label;
            linkage.add(functions,orphan);
            if (!advice.empty()) advice+="\n\n";
            advice+="[warn spec_linkage] "+orphan;
        }
        if (!advice.empty()) overall.add(functions,advice);
    }

    string json() const {
        const auto boolean=[](bool value)->string {return value?"true":"false";};
        const bool unique=duplication.ids.empty(),linked=linkage.ids.empty();
        // Single-file verification honors severity. Node's multi-file merge
        // instead requires every merged gate to pass, even a warning gate.
        return R"({"pass":)"+boolean(unique && (files==1 || linked))+
            R"(,"gates":[{"gate":"rule_conformance","pass":true,"anchors":[],"suggestion":null},)"+
            R"({"gate":"duplication","pass":)"+boolean(unique)+","+duplication.json()+
            R"(},{"gate":"spec_linkage","pass":)"+boolean(linked)+","+linkage.json()+
            R"(},{"gate":"coupling_delta","pass":true,"anchors":[],"suggestion":null},)"+
            R"({"gate":"convention_drift","pass":true,"anchors":[],"suggestion":null}],)"+
            overall.json()+"}";
    }
};

bool accumulate(Verdict& result,dag::TranslationUnit functions, std::span<const cache::CardQuery> domains,
                             const cache::CardStore& store, string path,string_view embed_model) {
    if (functions.empty()) return {};
    std::ranges::sort(functions,{},[](const auto& fn){return fn.anchors.id;});
    string text;
    for (const auto& fn:functions) {
        const auto& name=fn.normalized.name;
        if (!text.empty()) text+='\n';
        text+=name+" "+fn.signature_text;
    }
    auto match=cache::duplication(text,domains,embed_model,store);
    if (!match) return {};
    // isTestFilePath on the accepted ASCII, slash-separated .cpp paths.
    for (char& c:path) if (c>='A' && c<='Z') c+='a'-'A';
    const auto file=path.substr(path.rfind('/')+1);
    const bool test_file=("/"+path).contains("/__tests__/") || file.contains(".test.") || file.contains(".spec.");
    result.include(functions,*match,test_file);
    return true;
}

bool same_declarations(const dag::TranslationUnit& a,const dag::TranslationUnit& b) {
    if (a.size()!=b.size()) return false;
    for (std::size_t i=0;i<a.size();++i)
        if (a[i].signature_text!=b[i].signature_text ||
            a[i].normalized.signature!=b[i].normalized.signature) return false;
    return true;
}
}

std::optional<string> evaluate(std::vector<FileChange> changes,std::span<const CardQuery> cards,
                               string_view embed_model,const CardStore& store) {
    if (changes.empty()) return {};
    Verdict result;
    for (auto& file:changes)
        if (!accumulate(result,std::move(file.functions),cards,store,file.path,embed_model)) return {};
    return result.json();
}

std::optional<string> verify_git(std::span<const dag::ScopedSource> scope,string_view patch,
                                 std::span<const Membership> definitions,const string& root,
                                 const string& model,string_view embed_model,const CardStore& store) {
    auto context=ProjectAnalysis::build(scope,definitions,root,model);
    if (!context) return {};
    return context->verify(patch,embed_model,store);
}

std::optional<ProjectAnalysis> ProjectAnalysis::build(
        std::span<const dag::ScopedSource> scope,std::span<const Membership> definitions,
        const string& root,const string& model) {
    if (scope.empty() || scope.size()>64 || definitions.empty() || definitions.size()>64) return {};
    std::set<string> paths,domains;
    ProjectAnalysis analysis;
    for (const auto& file:scope) {
        if (!safe_relative(file.path) || !paths.insert(file.path).second ||
            !file.path.ends_with(".cpp") || !file.bytes.ends_with('\n') ||
            file.bytes.size()>65536 || std::ranges::count(file.bytes,'\n')>32) return {};
        auto unit=dag::anchor_verify_unit(file.bytes,file.path);
        if (!unit) return {};
        analysis.base.push_back(std::move(*unit));
    }

    for (const auto& def:definitions) {
        if (!domains.insert(def.domain).second) return {};
        CardQuery card{def.domain,{},model};
        for (std::size_t i=0;i<scope.size();++i) {
            const auto& path=scope[i].path;
            for (const auto& fn:analysis.base[i]) {
                const auto owns=def.owns(path,root+"/"+path,fn.normalized.name);
                if (!owns) return {};
                if (*owns) {
                    analysis.assigned.insert(fn.anchors.id);
                    card.anchors.push_back(fn.anchors.id);
                }
            }
        }
        if (!card.anchors.empty()) analysis.cards.push_back(std::move(card));
    }

    analysis.scope.assign(scope.begin(),scope.end());
    return analysis;
}

std::size_t ProjectAnalysis::functions() const {
    std::size_t count=0;
    for (const auto& unit:base) count+=unit.size();
    return count;
}

std::optional<string> ProjectAnalysis::verify(
        string_view patch,string_view embed_model,const CardStore& store) const {
    const auto targets=dag::resolve_change(scope,patch,dag::DiffFormat::git_index);
    if (!targets) return {};
    std::vector<FileChange> changes;
    for (const auto& target:*targets) {
        const auto& path=scope[target.index].path;
        const auto& original=base[target.index];
        const auto revised=dag::anchor_verify_unit(target.after_file,path);
        if (!revised || !same_declarations(original,*revised)) return {};
        // Only complete definitions may participate. Compare each hunk to the
        // full AST, then reparse Node's concatenated context and additions.
        string projected;
        std::vector<string> expected;
        for (const auto& delta:target.deltas) {
            auto before=dag::anchor_verify_unit(delta.before,path);
            auto after=dag::anchor_verify_unit(delta.after,path);
            if (!before || !after || !same_declarations(*before,*after)) return {};
            bool changed=false;
            for (std::size_t i=0;i<before->size();++i) {
                const auto& fn=(*before)[i];
                auto it=std::ranges::find(original,delta.start-1+fn.start_line,&dag::SourceAnchor::start_line);
                if (it==original.end() || it->anchors.id!=fn.anchors.id ||
                    !assigned.contains(fn.anchors.id)) return {};
                const auto& post=(*revised)[it-original.begin()];
                if (post.anchors.id!=(*after)[i].anchors.id) return {};
                changed |= post.anchors.id!=fn.anchors.id;
                expected.push_back(post.anchors.id);
            }
            if (!changed) return {};
            projected+=delta.after;
        }
        auto unit=dag::anchor_verify_unit(projected,path);
        if (!unit || unit->size()!=expected.size()) return {};
        for (std::size_t i=0;i<expected.size();++i)
            if ((*unit)[i].anchors.id!=expected[i]) return {};
        changes.push_back({path,std::move(*unit)});
    }
    return evaluate(std::move(changes),cards,embed_model,store);
}
}
