import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";
import { createRequire } from "node:module";
import { parse } from "../../../dist/dag/parser.js";
import { extractFunctions } from "../../../dist/dag/extract.js";
import { normalize, normalizeSignatureShape } from "../../../dist/dag/normalize.js";
import { assignAnchorId } from "../../../dist/dag/hash.js";
import { project, sourceInputs } from "./projection.mjs";

const cases = [
  ["empty", "void f(){}"],
  ["base", "int f(int a,bool b){return a;}"],
  ["rename", "int f(int x,bool y){return x;}"],
  ["format", "int /*a*/ f( int a , /*b*/ bool b ) { return a; }"],
  ["body", "int f(int a,bool b){int x=a+1;return x;}"],
  ["name", "int g(int a,bool b){return a;}"],
  ["result", "bool f(int a,bool b){return a;}"],
  ["type", "int f(char a,bool b){return a;}"],
  ["order", "int f(bool a,int b){return a;}"],
  ["arity", "int f(int a){return a;}"],
  ["constant", "int f(const int a,bool b){return a;}"],
  ["internal", "static int f(int a,bool b){return a;}"],
  ["inline", "inline int f(int a,bool b){return a;}"],
  ["noexcept", "int f(int a,bool b) noexcept {return a;}"],
  ["both", "static inline int f(const int a,bool b) noexcept {int x=a;return x;}"],
  ["bothReversed", "inline static int f(const int a,bool b) noexcept {int x=a;return x;}"],
  ["scope", "namespace N { int f(int a,bool b){return a;} }"],
  ["method", "struct A { int f() const {return 0;} };"],
  ["pointer", "int f(int *a){return 0;}"],
  ["ref", "int f(int& a){return a;}"],
  ["unnamed", "int f(int){return 0;}", "unsupported"],
  ["default", "int f(int a=1){return a;}", "unsupported"],
  ["duplicate", "int f(int a,int a){return a;}", "unsupported"],
  ["template", "template<class T> int f(T a){return 0;}", "unsupported"],
  ["conditional", "int f() noexcept(false){return 1;}", "unsupported"],
  ["trailing", "auto f() -> int {return 1;}", "unsupported"],
  ["nested", "namespace X {namespace N {class A {public: int f(const int& a,int *const b) const & noexcept {return a;} };}}"],
  ["renamed", "namespace X {namespace N {class A {public: int f(const int& x,int *const y) const & noexcept {return x;} };}}"],
  ["reordered", "namespace N {namespace X {class A {public: int f(const int& a,int *const b) const & noexcept {return a;} };}}"],
  ["className", "namespace X {namespace N {class B {public: int f(const int& a,int *const b) const & noexcept {return a;} };}}"],
  ["innerClass", "struct X {class N {int f(){return 0;} };};"],
  ["mutableMethod", "struct A {int f(){return 0;} };"],
  ["rvalueMethod", "struct A {int f() const && {return 0;} };"],
  ["rvalue", "int f(int&& a){return 0;}"],
  ["charPtr", "int f(char *a){return 0;}"],
  ["constPointer", "int f(int *const a){return 0;}"],
  ["constTarget", "int f(const int *a){return 0;}"],
  ["doublePointer", "int f(int **a){return 0;}"],
  ["pointerRef", "int f(int *&a){return 0;}"],
  ["mixed", "int f(int *a,int &b){return 0;}"],
  ["mixedSwap", "int f(int &a,int *b){return 0;}"],
  ["ptrReturn", "int *f(int *a){return a;}"],
  ["refReturn", "const int &f(const int &a){return a;}"],
  ["plainReturn", "int f(const int &a){return a;}"],
  ["tooDeep", "int f(int ***a){return 0;}", "unsupported"],
  ["anonymous", "namespace {int f(){return 0;}}", "unsupported"],
  ["compact", "namespace A::B {int f(){return 0;}}", "unsupported"],
  ["qualified", "int A::f(){return 0;}", "unsupported"],
  ["functionPointer", "int f(int (*g)(int)){return 0;}", "unsupported"],
  ["arrayRef", "int f(int (&a)[3]){return 0;}", "unsupported"],
  ["volatilePointer", "int f(int *volatile a){return 0;}", "unsupported"],
  ["unnamedRef", "int f(int&){return 0;}", "unsupported"],
  ["prototype", "int f(int a);", "no_body"],
  ["missing", "int f(int a,){return a;}", "syntax"],
];
const require = createRequire(import.meta.url);
const grammar = require.resolve("tree-sitter-wasms/out/tree-sitter-cpp.wasm");
const lines = [createHash("sha256").update(readFileSync(grammar)).digest("hex")];
const results = new Map();
for (const [key, source, policy = "ok"] of cases) {
  const tree = await parse(source, "cpp");
  try {
    assert.equal(tree.rootNode.hasError, policy === "syntax", key);
    const functions = extractFunctions(tree, source, "sample.cpp");
    assert.equal(functions.length, policy === "no_body" ? 0 : 1, key);
    const [fn] = functions;
    const body = fn?.bodyAst;
    const owner = body?.parent;
    const normalized = body ? normalize(body) : "";
    const signature = body ? normalizeSignatureShape(body) : "";
    const id = body ? assignAnchorId(fn, normalized, "sample.cpp") : "";
    results.set(key, { signature, id });
    const ancestors = [];
    for (let node = owner?.parent?.parent; node; node = node.parent) {
      const field = node.childForFieldName("name");
      ancestors.push([node.type, field?.type ?? "-", JSON.stringify(field?.text ?? "")]);
    }
    lines.push([key, policy, +tree.rootNode.hasError, owner?.parent?.type ?? "-",
      JSON.stringify(signature), JSON.stringify(normalized), JSON.stringify(id),
      ...(owner ? project(owner) : []), ...(ancestors.length ? [ancestors.length, ...ancestors.flat()] : [])].join(" "));
  } finally {
    tree.delete();
  }
}
const base = results.get("base");
for (const key of ["rename", "format"]) assert.deepEqual(results.get(key), base);
assert.equal(results.get("body").signature, base.signature);
assert.notEqual(results.get("body").id, base.id);
for (const key of ["name", "result", "type", "order", "arity", "constant",
                   "internal", "inline", "noexcept", "scope"]) {
  assert.notEqual(results.get(key).signature, base.signature, key);
  assert.notEqual(results.get(key).id, base.id, key);
}
assert.notEqual(results.get("both").signature, results.get("bothReversed").signature);
assert.deepEqual(results.get("nested"), results.get("renamed"));
for (const [a, b] of [
  ["nested", "reordered"], ["nested", "className"], ["method", "mutableMethod"],
  ["method", "rvalueMethod"], ["ref", "rvalue"], ["ref", "pointer"],
  ["pointer", "charPtr"], ["pointer", "constTarget"], ["constTarget", "constPointer"],
  ["doublePointer", "pointerRef"], ["mixed", "mixedSwap"], ["plainReturn", "refReturn"],
]) {
  assert.notEqual(results.get(a).signature, results.get(b).signature, a);
  assert.notEqual(results.get(a).id, results.get(b).id, a);
}
const data = lines.join("\n") + "\n";
if (process.argv[2] === "--emit") process.stdout.write(data);
else if (process.argv[2] === "--sources") process.stdout.write(sourceInputs(cases));
else {
  assert.equal(data, readFileSync(new URL("signature.golden", import.meta.url), "utf8"));
  assert.equal(sourceInputs(cases), readFileSync(new URL("signature.sources", import.meta.url), "utf8"));
}
