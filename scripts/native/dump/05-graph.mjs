// Run after npm run build. Only the Node implementation supplies expected values.
import assert from "node:assert/strict";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { parse } from "../../../dist/dag/parser.js";
import { extractFunctions, extractTypeDecls } from "../../../dist/dag/extract.js";
import { assignAnchorId } from "../../../dist/dag/hash.js";
import { normalize } from "../../../dist/dag/normalize.js";
import { buildFileNode } from "../../../dist/dag/merkle.js";
import { augmentGraph, buildGraph, extractEdgeInfo, extractFunctionEdgeInfo } from "../../../dist/graph/build.js";
import { extractReferenceSyntax } from "../../../dist/graph/reference-syntax.js";
import { resolveOverrideDispatch } from "../../../dist/graph/override-dispatch.js";
import { InMemoryCodeGraph } from "../../../dist/graph/in-memory.js";
import { filesContentKey, graphCacheKey } from "../../../dist/graph/cache.js";
import { buildSymbolIndex, findSymbol, callersOf, calleesOf } from "../../../dist/graph/symbol-lookup.js";
import { reachFrom, reachClosure } from "../../../dist/graph/traverse.js";
import { projectClassView } from "../../../dist/graph/view-projection.js";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
assert.ok(!args.length || (args.length === 1 && args[0] === "--check"));
const root = resolve(import.meta.dirname, "../../..");
const output = resolve(root, "native/tests/golden/05/graph.json");
const repoPath = "sample";
const sources = [
  ["lib/base.ts", "typescript", `
export class Base { run() { return 1; } idle() { return 0; } }
export class Derived extends Base { run() { return 2; } idle() { return 1; } }
export class View { constructor() {} get label() { return "ok"; } render() { return this.label; } }
export function makeView() { return new View(); }
export function makePanel() { return Object.freeze({ refresh() { return 4; } }); }
export function callback() { return 3; }
export function café() { return callback(); }
export function Äpfel() { return café(); }
export function recursive() { return recursive(); }
`],
  ["lib/facade.ts", "typescript", 'export { View as Panel, callback as notify } from "./base.js";'],
  ["ui/index.tsx", "tsx", `
import { Panel, notify as fire } from "../lib/facade";
import { makeView, makePanel, Base, callback, Äpfel } from "../lib/base.js";
import type { Derived } from "../lib/base.js";
export const app = (x: Base) => { x.run(); const v = makeView(); v.render(); return v.label; };
class PanelOwner { panel = makePanel(); view = new Panel(); paint() { this.panel.refresh(); return this.view.label; } }
function local() { const panel = makePanel(); panel.refresh(); }
class Owner { view = makeView(); show() { this.view.render(); return this.view.label; } }
function helper(callback: () => void) { callback(); }
function shadows() { const fire = () => 0; fire(); for (const callback of []) callback(); }
function indirect() { unknown.idle(); missing(); missing(); makeView().render(); }
function catchIt() { try { fire(); } catch (callback) { callback(); } }
function start() { new Panel(); app(new Base()); helper(callback); fire(); Äpfel(); }
start(); [1].map(fire); new Panel();
`],
  ["ui/mutations.ts", "typescript", `
import { callback as renamed } from "../lib/base.js";
function change() { renamed = () => 1; }
function bad() { renamed(); }
function good() { const emit = () => 1; emit(); }
function broken() { good(); const y = ; }
good();
`],
  ["cycle/a.ts", "typescript", 'export { loop } from "./b";'],
  ["cycle/b.ts", "typescript", 'export { loop } from "./a";'],
  ["cycle/use.ts", "typescript", 'import { loop } from "./a"; loop();'],
  ["amb/a.ts", "typescript", 'export function one() { return 1; }'],
  ["amb/a.tsx", "tsx", 'export function one() { return 2; }'],
  ["amb/use.ts", "typescript", 'import { one } from "./a.js"; one();'],
  ["model/items.cpp", "cpp", `
struct Shape { virtual int draw() = 0; };
struct Item : Shape { int draw() { return 2; } int size() { return 1; } };
struct Child : Item { int size() { return 3; } };
struct Tray { std::vector<Item> items() { return {}; } };
struct Box { Tray tray; Item item; void process() {
  for (auto& v : tray.items()) v.draw();
  for (Item& v : tray.items()) v.size();
  item.size(); this->item.draw();
} };
void test(Shape& s, External& e, std::vector<Item>& xs) {
  s.draw(); e.draw(); for (auto& x : xs) x.draw(); e.draw();
}
int field() { return 1; }
void writes(Item& x) { x.field = 3; x.field; }
void ping() { pong(); pong(); }
void pong() { ping(); }
`],
  ["other/local.cpp", "cpp", "int field(){ return 0; } int choose(){ return field(); }"],
  ["other/pair.cpp", "cpp", "int nearby(){ return field(); }"],
  ["net/unit.cs", "c_sharp", "partial class Unit { public int Load() { return Save(); } public int Run() { return Save(); } }"],
  ["net/part.cs", "c_sharp", "partial class Unit { public int Save() { return 1; } }"],
  ["net/test.cs", "c_sharp", "class Client { public int Start(Unit u) { return u.Load() + u.Run(); } }"],
  ["late/add.ts", "typescript", "function late() { start(); newer(); } function newer() { late(); missing(); }"],
];

async function analyzeFile([path, lang, source]) {
  const full = repoPath + "/" + path;
  const tree = await parse(source, lang);
  try {
    const fns = extractFunctions(tree, source, full);
    for (const fn of fns) assignAnchorId(fn, normalize(fn.bodyAst), path);
    const file = buildFileNode(full, fns, extractTypeDecls(tree, full));
    if (lang === "typescript" || lang === "tsx") file.referenceSyntax = extractReferenceSyntax(tree, fns);
    for (const fn of fns) {
      fn.edgeInfo = extractFunctionEdgeInfo(fn);
      delete fn.bodyAst;
    }
    return file;
  } finally {
    tree.delete();
  }
}

async function query(files, graph, rootPath) {
  const functions = files.flatMap(file => file.functions);
  const ctx = { functions };
  const view = new InMemoryCodeGraph(graph);
  const index = buildSymbolIndex(functions);
  const entries = functions.filter(fn => ["start", "test", "late", "checkout", "Total"].includes(fn.name)).map(fn => fn.id);
  const queries = [];
  for (const input of ["", "Start", "ar", "ÄPF", "CAFÉ", "run", "apply", "checkout", "Total", "0000000000000000", ...entries]) {
    queries.push({ input, find: await findSymbol(index, view, input),
      prefix: await findSymbol(index, view, input, { mode: "prefix", limit: 3 }),
      substring: await findSymbol(index, view, input, { mode: "substring", limit: 7 }),
      callers: await callersOf(ctx, view, input), callees: await calleesOf(ctx, view, input) });
  }
  const reachable = [];
  for (const id of graph.nodes.keys()) {
    const ids = nodes => nodes.map(n => n.id);
    reachable.push([id, ids(await view.reachable(id)), ids(await view.reachable(id, { direction: "incoming" })),
      ids(await view.reachable(id, { direction: "both", maxDepth: 2, kinds: ["calls"] }))]);
  }
  return { queries, entries, reachable, reach: await reachFrom(view, entries),
    bounded: await reachFrom(view, entries, { maxDepth: 1, edgeKinds: ["writes", "calls", "reads"] }),
    closure: await reachClosure(view, entries), dispatch: resolveOverrideDispatch(graph),
    projection: projectClassView(rootPath, files, functions, graph.edges),
    content: filesContentKey(files, rootPath), key: graphCacheKey(files, rootPath) };
}

const files = [];
for (const entry of sources) files.push(await analyzeFile(entry));
const graph = buildGraph(files);
const last = files.slice(-1);
const overlay = augmentGraph(buildGraph(files.slice(0, -1)), last, extractEdgeInfo(last));
const results = { sources, files, graph, overlay, sample: await query(files, graph, repoPath) };
for (const name of ["market", "recovery"]) {
  const context = JSON.parse(readFileSync(resolve(root, "native/tests/golden/context/" + name + ".json"), "utf8"));
  results[name] = await query(context.files, buildGraph(context.files), context.repoPath);
}
results.keys = [
  ["C:\\Source", [{ path: "c:/source/src/./tmp/../x.ts", hash: "a", contentHash: "b" }]],
  ["//srv/data", [{ path: "//SRV/DATA/../../x", hash: "x" }]],
  ["/", [{ path: "/repo/../x", hash: "x" }]],
  ["", [{ path: "😀\\b", hash: "h" }, { path: "\ue000", hash: "z" }]],
].map(([path, entries]) => [path, entries, filesContentKey(entries, path), graphCacheKey(entries, path)]);
const data = JSON.stringify(results, (_, value) => value instanceof Map || value instanceof Set ? [...value] : value, 2) + "\n";
if (args.length) assert.ok(readFileSync(output).equals(Buffer.from(data)), "graph golden differs");
else {
  mkdirSync(dirname(output), { recursive: true });
  writeFileSync(output, data);
}
console.log(files.length, "files,", graph.nodes.size, "nodes,", graph.edges.length, "edges,", graph.referenceEvidence.length, "references,", graph.unresolved.length, "drops,", Buffer.byteLength(data), "bytes");
