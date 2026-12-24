// Domain: static-anatomy
#include "dag/context_labels.hpp"
#include "dag/diff.hpp"
#include "dag/freeze.hpp"
#include "dag/script_types.hpp"
#include "dag_cases.hpp"

#include <algorithm>
#include <memory>
#include <variant>
#include <vector>

namespace anatomia::dag {
namespace {
constexpr auto kDiff = "match overloads and duplicate signatures in source order";
LAPILLI_TEST(kDiff) {
    const auto before = cases::analyze("a.cpp",
                                       "void gone(){} int f(bool x){return 1;} int f(int x){return "
                                       "x;} int f(int x){return 0;} void lost(){}");
    const auto after = cases::analyze(
        "a.cpp",
        "void added(){} int f(int x){return x;} int f(bool x){/*ok*/return 1;} void extra(){}");
    const auto diff = diff_files(before, after);
    LAPILLI_CHECK_EQ(diff.removed.size(), 2U);
    LAPILLI_CHECK_EQ(diff.removed[0].name, "gone");
    LAPILLI_CHECK_EQ(diff.removed[1].name, "lost");
    LAPILLI_CHECK_EQ(diff.added.size(), 2U);
    LAPILLI_CHECK_EQ(diff.added[0].name, "added");
    LAPILLI_CHECK_EQ(diff.added[1].name, "extra");
    LAPILLI_CHECK_EQ(diff.unchanged.size(), 1U);
    LAPILLI_CHECK(diff.unchanged[0].id == after.functions.at(2).id);
    LAPILLI_CHECK_EQ(diff.changed.size(), 1U);
    LAPILLI_CHECK(diff.changed[0].first.id == before.functions.at(3).id);
    LAPILLI_CHECK(diff.changed[0].second.id == after.functions.at(1).id);
}

constexpr auto kLifetime =
    "detached body retains field identity and only name-bearing ancestor data";
LAPILLI_TEST(kLifetime) {
    std::shared_ptr<const AstNode> frozen;
    {
        auto tree =
            parse(u"namespace N { struct S { int& get(){int a=1,b=2;return a;} }; }", Lang::Cpp);
        LAPILLI_CHECK(tree);
        auto functions = extract_functions(*tree);
        LAPILLI_CHECK_EQ(functions.size(), 1U);
        LAPILLI_CHECK_EQ(functions[0].name, "get");
        frozen = functions[0].body_ast;
        LAPILLI_CHECK(frozen && !tree->node_info(*frozen));
        const auto direct = freeze_body(tree->root_node());
        LAPILLI_CHECK(!direct->parent && direct->text == tree->root_node().text);
    }
    const AstNode outer{};
    AstNode orphan{};
    orphan.parent = &outer;
    const auto alone = freeze_body(orphan);
    LAPILLI_CHECK(alone && !alone->parent);
    const auto* owner = frozen->parent;
    LAPILLI_CHECK(owner && owner->child_for_field_name("body") == frozen.get());
    const auto decl = frozen->descendants_of_type("declaration");
    LAPILLI_CHECK_EQ(decl.size(), 1U);
    const auto fields = decl[0]->children_for_field_name("declarator");
    LAPILLI_CHECK_EQ(fields.size(), 2U);
    LAPILLI_CHECK(fields[0] == decl[0]->child_for_field_name("declarator"));
    LAPILLI_CHECK(fields[1]->parent == decl[0] && fields[1]->text == "b=2");
    LAPILLI_CHECK(owner->parent && owner->parent->text.empty() && owner->parent->children.empty());
    LAPILLI_CHECK(normalize_signature_shape(*frozen).starts_with("(sig (scope N::S)"));
    LAPILLI_CHECK(normalize(*frozen).contains("$v1"));
}

constexpr auto kDiagnostics = "hash lifecycle, checkout-relative anchors and missing child errors";
LAPILLI_TEST(kDiagnostics) {
    auto left =
        cases::analyze("a.ts", "function f(x:number){let a=x+42;return a;}", "/checkout/a.ts");
    auto right =
        cases::analyze("a.ts", "function f(y:number){let b=y+7;return b;}", "/worktree/a.ts");
    LAPILLI_CHECK(left.hash == right.hash);
    auto& fn = left.functions.at(0);
    const auto body = normalize(*fn.body_ast);
    LAPILLI_CHECK(body.contains("$v0") && body.contains("$p0") && body.contains("(number)"));
    const auto old_id = fn.id;
    const auto structural = fn.structural_hash;
    LAPILLI_CHECK(assign_anchor_id(fn, body));
    LAPILLI_CHECK(fn.id != old_id && fn.structural_hash == structural);
    fn.body_ast.reset();
    const auto released = assign_anchor_id(fn, body);
    LAPILLI_CHECK(!released && released.error().code == DagError::MissingBody);
    LAPILLI_CHECK_EQ(released.error().message,
                     "assignAnchorId: bodyAst already released for \"f\"");
    fn.id.reset();
    const auto invalid = build_file_node(left.path, left.functions);
    LAPILLI_CHECK(!invalid && invalid.error().code == DagError::MissingAnchor);
    right.hash.reset();
    const auto repo = build_repo_node({left, right});
    LAPILLI_CHECK(!repo && repo.error().code == DagError::MissingFileHash);
}

constexpr auto kTypes =
    "script receiver inference, conflicting assignments, accessors and factories";
LAPILLI_TEST(kTypes) {
    const auto file = cases::analyze("fields.ts", R"(
class View extends ns.Base implements I {
  arrow = () => { return this.value; };
  adapter = make();
  constructor(public readonly api: Api, key: string) {
    this.alt = new A(); this.alt = new B();
    const fn=()=>{this.value=new Box();};
    function unrelated(){this.inner=new Other();}
  }
  get state(){return this.value;}
  set state(x: Box){this.value=x;}
}
function make(){return Object.freeze({run(){ return true; }});}
)");
    const auto& type = file.types.value().at(0);
    const auto& fields = type.fields.value();
    LAPILLI_CHECK_EQ(fields.size(), 3U);
    LAPILLI_CHECK(fields[0].name == "adapter" && fields[0].init_call == "make");
    LAPILLI_CHECK(fields[1].name == "api" && fields[1].type == "Api");
    LAPILLI_CHECK(fields[2].name == "value" && fields[2].type == "Box");
    LAPILLI_CHECK_EQ(file.functions.size(), 8U);
    LAPILLI_CHECK_EQ(file.functions[0].name, "<anonymous>");
    LAPILLI_CHECK(file.functions[4].accessor == FunctionNode::Accessor::Get);
    LAPILLI_CHECK(file.functions[5].accessor == FunctionNode::Accessor::Set);
    LAPILLI_CHECK(file.functions[5].params.value().at(0).type == "Box");
    LAPILLI_CHECK_EQ(std::get<std::string>(file.functions[6].return_type),
                     factory_type_name("make"));
    LAPILLI_CHECK(file.functions[7].enclosing_type == "make()");
}

constexpr auto kLabels = "callback labels and nested or flat conditional branches";
LAPILLI_TEST(kLabels) {
    auto tree =
        parse(u"on('click',()=>{},[this, x.\u00a0y, 'a b'], [other()], []);", Lang::TypeScript);
    LAPILLI_CHECK(tree);
    const auto args = tree->root_node().descendants_of_type("arguments");
    LAPILLI_CHECK(!args.empty());
    const auto labels = argument_labels(args[0]->named_children, 1);
    const std::vector<std::string> expected{"'click'", "[this,x.y,'ab']", "[]"};
    LAPILLI_CHECK(labels == expected);
    const auto functions = extract_functions(*tree);
    LAPILLI_CHECK(functions.at(0).lexical_context.value().at(0).contains("callback"));
    auto cpp = cases::analyze(
        "view.hpp", "#ifdef VIEW\nint f(){return 0;}\n#else\nint f(){return 1;}\n#endif\n");
    LAPILLI_CHECK_EQ(cpp.functions.at(0).lexical_context.value().at(0), "preproc:ifdef:VIEW");
    LAPILLI_CHECK_EQ(cpp.functions.at(1).lexical_context.value().at(1), "preproc:else");
    const auto cs = cases::analyze("a.cs", R"(
class View {
#if FIRST
#if INNER
  void A(){}
#endif
  void B(){}
#elif SECOND
  void C(){}
#else
  void D(){}
#endif
  void E(){}
})");
    const std::vector<std::vector<std::string>> contexts{
        {"class_declaration:View", "preproc:if:INNER", "function:A"},
        {"class_declaration:View", "preproc:if:FIRST", "function:B"},
        {"class_declaration:View", "preproc:elif:SECOND:FIRST", "function:C"},
        {"class_declaration:View", "preproc:else:FIRST", "function:D"},
        {"class_declaration:View", "function:E"}};
    LAPILLI_CHECK_EQ(cs.functions.size(), contexts.size());
    for (std::size_t i = 0; i < contexts.size(); ++i) {
        LAPILLI_CHECK(cs.functions[i].lexical_context.value() == contexts[i]);
    }
}

constexpr auto kNative = "C++ and C# generic element types, constructors and local functions";
LAPILLI_TEST(kNative) {
    const auto cpp = cases::analyze(
        "s.hpp", "struct S: Base { Vec<Item> items; Vec<Item> get(Vec<Item> v){return v;} };");
    const auto& field = cpp.types.value().at(0).fields.value().at(0);
    LAPILLI_CHECK_EQ(std::get<std::string>(field.element_type), "Item");
    const auto& fn = cpp.functions.at(0);
    LAPILLI_CHECK_EQ(std::get<std::string>(fn.return_element_type), "Item");
    LAPILLI_CHECK_EQ(std::get<std::string>(fn.params.value().at(0).element_type), "Item");
    const auto cs = cases::analyze(
        "c.cs",
        "class C { public C(){} int F(int x){ int y=x; int Local(){return y;} return Local(); } }");
    LAPILLI_CHECK_EQ(cs.functions.size(), 3U);
    LAPILLI_CHECK_EQ(cs.functions[0].name, "C");
    LAPILLI_CHECK_EQ(cs.functions[2].name, "Local");
    const auto renamed = cases::analyze(
        "c.cs", "class C { int F(int a){ int b=a; int Local(){return b;} return Local(); } }");
    LAPILLI_CHECK(renamed.functions.at(0).id == cs.functions[1].id);
}
} // namespace
} // namespace anatomia::dag
