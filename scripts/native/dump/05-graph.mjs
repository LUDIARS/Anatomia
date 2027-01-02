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
const check = args.length === 1 && args[0] === "--check";
const queryReference = args.length === 2 && args[0] === "--query-reference" ? resolve(args[1]) : null;
assert.ok(!args.length || check || queryReference, "usage: 05-graph.mjs [--check|--query-reference <file>]");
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
if (check) assert.ok(readFileSync(output).equals(Buffer.from(data)), "graph golden differs");
else if (!queryReference) {
  mkdirSync(dirname(output), { recursive: true });
  writeFileSync(output, data);
}
console.log(files.length, "files,", graph.nodes.size, "nodes,", graph.edges.length, "edges,", graph.referenceEvidence.length, "references,", graph.unresolved.length, "drops,", Buffer.byteLength(data), "bytes");

// A second corpus exercises the real CLI and the transport-independent handlers on disk.
// Keep it in this staged dumper so the common --check regenerates both 05 files.
async function queryFixture() {
  const { spawnSync } = await import("node:child_process");
  const { mkdtempSync, rmSync } = await import("node:fs");
  const { tmpdir } = await import("node:os");
  const dir = mkdtempSync(resolve(tmpdir(), "anatomia-query-"));
  const env = { PATH: process.env.PATH, HOME: dir, ANATOMIA_HOME: resolve(dir, "home"),
    ANATOMIA_VESTIGIUM: "0", GIT_CONFIG_NOSYSTEM: "1", GIT_CONFIG_GLOBAL: "/dev/null", TZ: "UTC" };
  const fixture = {
    "src/shop.ts": "export function pay() { return total() + tax(); }\n" +
      "export function total() { return tax(); }\nexport function tax() { return 3; }\n" +
      "export function café() { return pay(); }\n",
    "src/main.ts": 'import { pay } from "./shop";\nexport function start() { return pay(); }\n',
    "src/names.ts": Array.from({ length: 22 }, (_, i) => "function item" + i + "() {}\n").join(""),
    "spec/手順.md": "# 注文\n\n注文の手順\n",
    "manual/index.md": "# 支払\n",
  };
  const projectPath = resolve(dir, "shop");
  const name = "Shop Demo";
  const id = "shop-demo";
  const cli = [];
  const mcp = [];
  function stable(text) {
    return text.replaceAll(JSON.stringify(dir).slice(1, -1), "<tmp>").replaceAll(dir, "<tmp>")
      .replace(/("addedAt":\s*")([^"]+)"/g, (_, prefix, time) => {
        assert.equal(new Date(time).toISOString(), time);
        return prefix + '<time>"';
      });
  }
  function command(...argv) {
    const result = spawnSync(process.execPath, [resolve(root, "bin/anatomia.mjs"), ...argv],
      { cwd: projectPath, env, encoding: "utf8" });
    if (result.error) throw result.error;
    assert.equal(result.signal, null);
    assert([0, 1].includes(result.status));
    assert(!result.stderr || result.stderr.startsWith("anatomia: "), result.stderr);
    cli.push({ argv, code: result.status, stdout: stable(result.stdout), stderr: stable(result.stderr) });
  }
  try {
    for (const [path, source] of Object.entries(fixture)) {
      const file = resolve(projectPath, path);
      mkdirSync(dirname(file), { recursive: true });
      writeFileSync(file, source);
    }
    for (const key of Object.keys(process.env)) if (key.startsWith("ANATOMIA_")) delete process.env[key];
    Object.assign(process.env, env);
    const { analyze } = await import("../../../dist/core.js");
    const { createHandlers } = await import("../../../dist/adapters/mcp.js");
    const { ProjectManager } = await import("../../../dist/project/manager.js");
    const analysis = await analyze(projectPath);
    const anchor = analysis.functions.find(fn => fn.name === "pay")?.id;
    assert.match(anchor, /^[0-9a-f]{16}$/);
    command("project", "list");
    command("project", "list", "-j");
    command("project", "analyze", "absent");
    command("project", "add", name, ".", "--json");
    command("project", "add", "Other", "../sibling");
    command("project", "list");
    command("project", "spec", "-j");
    command("project", "spec", id, "--set", "manual", "--set", "spec");
    command("project", "list", "--json");
    command("project", "spec", id, "--set", "missing");
    command("project", "spec", id, "--clear", "-j");
    command("project", "analyze", id, "--path", "src/shop.ts", "--no-spec", "--json");
    command("project", "analyze", "--path", "src/main.ts", "--path", "src/shop.ts", "--no-domains");
    command("find", "pay");
    command("find", "--mode", "prefix", "ITEM", "-j");
    command("find", "AFÉ", "--repo", ".", "--json");
    command("find", "-p", id, "--repo", "../sibling", "a", "--mode", "substring", "--limit", "2tail", "-j");
    command("find", "absent");
    command("find", "item", "--limit", "-2");
    command("find", "item", "--limit", "NaN", "-j");
    command("callers", "tax", "-r", ".", "-j");
    command("callers", anchor, "--project", id);
    command("callees", "pay", "--limit", "1", "-j");
    command("callees", anchor);
    command("callees", "0000000000000000");
    command("find", "pay", "--mode", "invalid");
    command("project", "list", "--path", "src");
    command("project", "spec", "--clear", "--set", ".");
    command("project", "remove", "absent", "--json");
    command("project", "remove", id);
    command("project", "list", "-j");
    command("project", "remove", "other", "-j");

    const single = createHandlers(analysis);
    const managed = createHandlers(await ProjectManager.load({ homeDir: resolve(dir, "managed") }));
    async function tool(scope, suffix, input = {}) {
      const method = "anatomia." + suffix;
      const handlers = scope === "managed" ? managed : single;
      const value = await handlers[method](input);
      mcp.push({ scope, method, input: JSON.parse(stable(JSON.stringify(input))),
        result: stable(JSON.stringify(value)) });
      return value;
    }
    await tool("single", "find", { name: "ITEM", project: "ignored" });
    await tool("single", "find", { name: "TO", mode: "prefix", limit: 1 });
    await tool("single", "callers", { symbol: anchor });
    await tool("single", "callees", { symbol: "pay" });
    assert((await tool("single", "impact", { anchor })).anchors.length > 0);
    await tool("single", "impact", { anchor: "unknown" });
    await tool("managed", "projects.list");
    await tool("managed", "projects.add", { name, rootPath: projectPath });
    await tool("managed", "projects.list");
    assert.equal((await tool("managed", "projects.analyze")).cacheHit, false);
    assert.equal((await tool("managed", "projects.analyze", { project: id })).cacheHit, true);
    await tool("managed", "find", { name: "afÉ", mode: "substring", project: id });
    await tool("managed", "callers", { symbol: "tax", limit: 1 });
    await tool("managed", "callees", { symbol: anchor, project: id });
    await tool("managed", "impact", { anchor });
    for (const [scope, handlers, suffix, input] of [
      ["single", single, "projects.list", {}],
      ["managed", managed, "find", { name: "pay", project: "absent" }],
    ]) {
      const method = "anatomia." + suffix;
      await assert.rejects(handlers[method](input), error => {
        mcp.push({ scope, method, input, error: error.message });
        return true;
      });
    }
    return { fixture, cli, mcp };
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}
const queries = await queryFixture();
const queryOutput = queryReference ?? resolve(dirname(output), "queries.json");
const queryData = Buffer.from(JSON.stringify(queries, null, 2) + "\n");
if (check) assert(readFileSync(queryOutput).equals(queryData), "query golden differs");
else writeFileSync(queryOutput, queryData, { flag: queryReference ? "wx" : "w" });
console.log(queries.cli.length, "CLI and", queries.mcp.length, "direct MCP cases");
