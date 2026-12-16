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
  ["local", "int f(){int x=1;return x;}", "unsupported"],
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
for (const [name, source, policy = "ok"] of cases) {
  const tree = await parse(source, "cpp");
  try {
    const [fn] = extractFunctions(tree, source, "sample.cpp");
    const body = fn?.bodyAst;
    assert.equal(tree.rootNode.hasError, policy === "syntax");
    const norm = body ? normalize(body) : "";
    const id = body ? assignAnchorId(fn, norm, "sample.cpp") : "";
    const params = body?.parent.descendantsOfType("parameter_list")[0];
    lines.push([name, +tree.rootNode.hasError, +!!body, policy,
      body?.startPosition.row ?? -1, body?.startPosition.column ?? -1,
      JSON.stringify(norm), JSON.stringify(fn?.signatureShape ?? ""), JSON.stringify(id),
      ...(body ? [...project(params), ...project(body)] : [])].join(" "));
  } finally {
    tree.delete();
  }
}
const data = lines.join("\n") + "\n";
if (process.argv[2] === "--emit") process.stdout.write(data);
else assert.equal(data, readFileSync(new URL("normalize.golden", import.meta.url), "utf8"));
