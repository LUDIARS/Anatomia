// Freeze parser projections and raw Node results, including recovery trees.
// The fourth column is the native subset policy, never an oracle substitution.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";
import { createRequire } from "node:module";
import { parse } from "../../../dist/dag/parser.js";
import { extractFunctions } from "../../../dist/dag/extract.js";
import { normalize } from "../../../dist/dag/normalize.js";
import { assignAnchorId } from "../../../dist/dag/hash.js";

const require = createRequire(import.meta.url);
const grammar = require.resolve("tree-sitter-wasms/out/tree-sitter-cpp.wasm");
const checksum = createHash("sha256").update(readFileSync(grammar)).digest("hex");
const cases = [
  ["empty", "", "no_body"],
  ["braces", "int f(){}"],
  ["comment", "int f(){/* 空 */}"],
  ["void", "void f(){return;}"],
  ["sum", "int f(int a,int b){return a+b;}"],
  ["rename", "int f(int x,int y){return x+y;}"],
  ["offset", "// 位置🍏\r\n\r\nint f(int a, int b) {\r\n  return a /* 注 */ + b; }"],
  ["reverse", "int f(int a,int b){return b+a;}"],
  ["subtract", "int f(int a,int b){return a-b;}"],
  ["nested", "int f(int a){return a+2-0xff;}"],
  ["free", "int f(){return external;}"],
  ["utf8", 'auto f(){return "日本語🍏";}'],
  ["composed", 'auto f(){return "é";}'],
  ["decomposed", 'auto f(){return "e\u0301";}'],
  ["depth64", "int f(){return " + Array(64).fill("1").join("+") + ";}"],
  ["depth65", "int f(){return " + Array(65).fill("1").join("+") + ";}", "depth"],
  ["missing", "int f(){return 3 + ;}", "syntax"],
  ["broken", "int f( {", "syntax"],
  ["local", "int f(){int x=1;return x;}"],
  ["localRename", "int f(){ int /* name */ result = 1; return result; }"],
  ["literalChange", "int f(){int x=2;return x;}"],
  ["returnChange", "int f(){int x=1;return 1;}"],
  ["plain", "int f(){int x,y=2;return y;}"],
  ["multiple", "int f(int p){int a=p,b=a+1;return b-a;}"],
  ["multipleRename", "int f(int n){int start=n,end=start+1;return end-start;}"],
  ["order", "int f(){int a=1;int b=2;return a-b;}"],
  ["swapped", "int f(){int b=2;int a=1;return a-b;}"],
  ["flat", "int f(){int a=1;int b=2;return a;}"],
  ["inner", "int f(){int a=1;{int b=2;}return a;}"],
  ["shadow", "int f(){int a=1;{int a=2;}return a;}"],
  ["shadowRename", "int f(){int n=1;{int n=2;}return n;}"],
  ["shadowParam", "int f(int x){int a=x;{int x=1;}return x;}"],
  ["distinctParam", "int f(int x){int a=x;{int y=1;}return x;}"],
  ["siblings", "int f(){{int a=1;}{int a=2;}return 0;}"],
  ["siblingNames", "int f(){{int a=1;}{int b=2;}return 0;}"],
  ["localString", 'auto f(){int n=1;return "n🍏";}'],
  ["block64", "int f()" + "{".repeat(64) + "int a=1;" + "}".repeat(64)],
  ["block65", "int f()" + "{".repeat(65) + "int a=1;" + "}".repeat(65), "depth"],
  ["badInit", "int f(){int x=;return x;}", "syntax"],
  ["localPointer", "int f(){int *p;return 0;}", "unsupported"],
  ["localArray", "int f(){int a[2];return 0;}", "unsupported"],
  ["initCall", "int f(){int x=g();return x;}", "unsupported"],
  ["qualifier", "int f(){const int x=1;return x;}", "unsupported"],
  ["call", "int f(){return g();}", "unsupported"],
  ["pointer", "int f(int *p){return 0;}", "unsupported"],
  ["operator", "int f(){return 3*4;}", "unsupported"],
];

// One record per line. Only leaves require text. Literal contents are opaque.
function project(node) {
  const children = node.type === "string_literal" ? [] : node.children.filter(Boolean);
  const text = children.length ? "" : node.text;
  assert(!/[\x00-\x1f]/.test(text));
  return [node.type, +node.isNamed, +node.isExtra, JSON.stringify(text),
    children.length, ...children.flatMap(project)];
}
const lines = [checksum];
const outputs = new Map();
for (const [name, source, policy = "ok"] of cases) {
  const tree = await parse(source, "cpp");
  try {
    const [fn] = extractFunctions(tree, source, "sample.cpp");
    const body = fn?.bodyAst;
    assert.equal(tree.rootNode.hasError, policy === "syntax");
    const norm = body ? normalize(body) : "";
    const id = body ? assignAnchorId(fn, norm, "sample.cpp") : "";
    outputs.set(name, { norm, id });
    const params = body?.parent.descendantsOfType("parameter_list")[0];
    lines.push([name, +tree.rootNode.hasError, +!!body, policy,
      body?.startPosition.row ?? -1, body?.startPosition.column ?? -1,
      JSON.stringify(norm), JSON.stringify(fn?.signatureShape ?? ""), JSON.stringify(id),
      ...(body ? [...project(params), ...project(body)] : [])].join(" "));
  } finally {
    tree.delete();
  }
}
for (const [left, right] of [
  ["local", "localRename"], ["multiple", "multipleRename"], ["shadow", "shadowRename"],
]) assert.deepEqual(outputs.get(left), outputs.get(right));
for (const [left, right] of [
  ["flat", "inner"], ["inner", "shadow"], ["shadowParam", "distinctParam"],
  ["siblings", "siblingNames"], ["order", "swapped"], ["local", "literalChange"],
  ["local", "returnChange"],
]) {
  assert.notEqual(outputs.get(left).norm, outputs.get(right).norm);
  assert.notEqual(outputs.get(left).id, outputs.get(right).id);
}
const data = lines.join("\n") + "\n";
if (process.argv[2] === "--emit") process.stdout.write(data);
else assert.equal(data, readFileSync(new URL("normalize.golden", import.meta.url), "utf8"));
