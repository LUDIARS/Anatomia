import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { parse } from "../../../dist/dag/parser.js";
import { extractFunctions } from "../../../dist/dag/extract.js";
import { normalize } from "../../../dist/dag/normalize.js";
import { assignAnchorId } from "../../../dist/dag/hash.js";
import { buildSymbolIndex, findSymbol } from "../../../dist/graph/symbol-lookup.js";

const cases = [
  ["overloads", [
    "int z(){return 4;}",
    "namespace N {",
    "int f(int x){return x;}",
    "class C {public: int f(bool x) const {return 1;} int f(int a){return a+1;} };",
    "}",
    "int N::D::f(int a) const {return a;}",
    "int N::g(){return 5;}",
  ].join("\n"), ["f", "N::f", "N::C::f", "N::D::f", "D::F", "missing", "z"]],
  ["reordered", "int z(); int b(){return 2;} int a(){return 1;} int z(){return 0;}", ["a","b","z"]],
  ["sameLine", "int fooZ(){return 1;} int fooA(){return 2;} int foo_(){return 3;} int foo2(){return 4;} int fooa(){return 5;}", ["FOO"]],
  ["scopes", "namespace A::B {int f(){return 1;}} namespace C {struct D {int f(){return 1;} };}", ["f","A::B::f","C::D::f"]],
  ["outOfLine", "namespace A {int C::f(int x){return x;} int C::f(bool x){return 0;}}", ["f","C::f","A::C::f"]],
  ["mixed", "int f(){return 1;}\nint X::f(){return 2;}\nint f(int x){return x;}", ["f","X::f","F"]],
  ["repeat", "int f(){return 0;} int f(){return 0;}", ["f"]],
  ["limit", Array.from({length: 21}, (_, i) => "int item" + i + "(){return " + i + ";}").join("\n"), ["item"]],
  ["prototype", "int f(int x);", ["f"]],
  ["syntax", "int good(){return 1;} int broken(){return 3+;}", [], "syntax"],
  ["unsupported", "int good(){return 1;} int bad(){return call();}", [], "unsupported"],
];
const rows = [];
const quote = JSON.stringify;
for (const [key, source, queries, policy = "ok"] of cases) {
  const tree = await parse(source, "cpp");
  try {
    assert.equal(tree.rootNode.hasError, policy === "syntax");
    const functions = extractFunctions(tree, source, "sample.cpp");
    rows.push([key, policy, Buffer.from(source).toString("hex"), functions.length, queries.length].join(" "));
    const qualified = [];
    for (const fn of functions) {
      const body = normalize(fn.bodyAst);
      const id = assignAnchorId(fn, body, "sample.cpp");
      // Use Node's lexical scope separately from its raw symbol index key.
      const scope = /^\(sig \(scope ([^)]*)\)/.exec(fn.signatureShape)[1];
      qualified.push(scope ? scope + "::" + fn.name : fn.name);
      rows.push([quote(fn.name), quote(qualified.at(-1)), fn.sourceRange.start.line,
        quote(fn.signatureShape), quote(body), id].join(" "));
    }
    const index = buildSymbolIndex(functions);
    for (const query of queries) {
      const graph = { fanCounts: async () => ({ fanIn: 0, fanOut: 0 }) };
      const hits = await findSymbol(index, graph, query);
      const scoped = functions.filter((_, i) => qualified[i] === query);
      rows.push([quote(query), hits.length, ...hits.map(h => h.anchor),
        scoped.length, ...scoped.map(f => f.id)].join(" "));
    }
  } finally {
    tree.delete();
  }
}
const data = rows.join("\n") + "\n";
if (process.argv[2] === "--emit") process.stdout.write(data);
else assert.equal(data, readFileSync(new URL("unit.golden", import.meta.url), "utf8"));
