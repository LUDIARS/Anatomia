// Node 22 is the oracle for the prepared domain locator: the index, its files and its queries.
import crypto from "node:crypto";
import { mkdir, mkdtemp, readFile, readdir, rm, unlink, writeFile } from "node:fs/promises";
import { syncBuiltinESMExports } from "node:module";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

// A fixed generation keeps the pointer and the directory name stable.
const generation = "00000000-0000-4000-8000-000000000000";
crypto.randomUUID = () => generation;
syncBuiltinESMExports();
const { buildDomainLocator } = await import("../../../dist/web-cache/domain-locator.js");
const { readLocatorComments } = await import("../../../dist/web-cache/domain-locator-comments.js");
const store = await import("../../../dist/web-cache/domain-locator-store.js");
const { Hono } = await import("hono");
const { mountWebCacheRoutes } = await import("../../../dist/adapters/web/routes/web-cache.js");
const { createHandlers } = await import("../../../dist/adapters/mcp.js");
const { ProjectManager } = await import("../../../dist/project/manager.js");

const out = fileURLToPath(new URL("../../../native/tests/golden/03/web-cache/locator.json", import.meta.url));
const check = process.argv.includes("--check");

const sources = {
  "src/a.ts": "// first line\n/* block */\n/// @doc  spaced\nexport function a() {}\n\nconst x = 1;\nfunction b() {}\n",
  "src/crlf.cs": "/** summary\r\n * 会計 😀\r\n */\r\nvoid Total() {}\r\n\u3000// wide\u3000\r\nvoid Round() {}",
  "src/long.ts": Array.from({ length: 12 }, (_, i) => `// line ${i} ${"あ😀".repeat(12)}`).join("\n") + "\nfunction long() {}\n",
};
const fn = (id, name, filePath, line) => ({ id, name, sourceRange: { filePath, start: { line, column: 0 }, end: { line, column: 1 } } });
const functions = [
  fn("a1", "Alpha", "<root>/src/a.ts", 3), fn("b1", "beta", "src\\a.ts", 6),
  fn("c1", "Total", "<root>/src/crlf.cs", 3), fn("c2", "ROUND", "src/crlf.cs", 5),
  fn("l1", "long", "src/long.ts", 12), fn("far", "Far", "src/long.ts", 99),
  // The same anchor twice, and two anchors at one position.
  fn("dup", "copy", "src/a.ts", 0), fn("dup", "copy", "src/crlf.cs", 0),
  fn("x1", "same", "src/same.ts", 7), fn("x2", "same", "src/same.ts", 7),
  fn("o1", "outside", "<root>/../elsewhere/o.ts", 1), fn("o2", "outside", "../o.ts", 1),
  fn("m1", "missing", "src/none.ts", 0), fn("", "blank", "src/a.ts", 1), fn(undefined, "none", "src/a.ts", 2),
];
const at = (id, file, line) => ({ id, file, line });
const program = (programDomainId, codeSymbols) => ({ programDomainId, weight: 1, codeSymbols });
const spec = id => ({ id, heading: id, excerpt: "", file: "", line: null });
const business = { domains: [
  { id: "sales", name: "会計", specRefs: [spec("spec:b"), spec("spec:a")], programDomains: [
    program("p1", [at("k1", "src/crlf.cs", 3), at("k2", "src\\a.ts", 3), at("k3", "src/same.ts", 7), at("k4", "src/a.ts", null)]),
    program("p2", [at("k1", "src/crlf.cs", 3), at("k5", "src/unknown.ts", 1)]),
  ] },
  { id: "Ábc", name: "empty", specRefs: [], programDomains: [] },
  { id: "shared", name: "shared", specRefs: [spec("spec:z")], programDomains: [program("p1", [at("k2", "src/a.ts", 3)])] },
] };
const owner = (...clauses) => ({ businessDomainId: "sales", weight: 1, evidence: { codeSymbols: [], specClauses: clauses.map(id => at(id, "", null)) } });
const programs = { layers: [
  { layer: "domain", domains: [
    { id: "shared", codeSymbolIds: ["dup", "a1", "missing-id", "b1", "a1"], businessDomains: [owner("spec:b", "spec:a"), owner("spec:a", "spec:😀", "spec:～")] },
    { id: "zeta", codeSymbolIds: ["x2", "x1", "c2", "l1", "dup"], businessDomains: [] },
  ] },
  { layer: "application", domains: [{ id: "abd", codeSymbolIds: ["o1"], businessDomains: [] }] },
] };

const catalog = `${generation}/catalog.json`;
const edit = (file, change) => ({ file, change });
const queries = [
  ["domains"], ["functions", "sales"], ["functions", "shared"], ["functions", "shared", 50, 0, "program"],
  ["functions", "shared", 50, 0, "business"], ["functions", "shared", 50, 0, ""], ["functions", "sales", 50, 0, "program"],
  ["functions", "unknown"], ["functions", "zeta", 2, 0], ["functions", "zeta", 2, 2], ["functions", "zeta", 2, 9],
  ["functions", "zeta", 0, -1], ["functions", "zeta", 1.5, 0.5], ["functions", "zeta", 500, 1],
  ["functions", "zeta", 50, 0, "program", "SAM"], ["functions", "zeta", 50, 0, "program", "round"],
  ["functions", "zeta", 50, 0, "program", ""], ["functions", "zeta", 50, 0, "program", "nothing"],
  ["function", "a1"], ["function", "dup"], ["function", "none"],
];
const broken = [
  edit("current.json", null), edit("current.json", "{"), edit("current.json", "null"), edit("current.json", "[]"),
  edit("current.json", "\ufeff{}"), edit("current.json", JSON.stringify({ generation: "../" + generation.slice(3) })),
  edit("current.json", JSON.stringify({ generation: 1 })), edit(catalog, null), edit(catalog, "{}"),
  edit(catalog, value => ({ ...value, version: 2 })), edit(catalog, value => ({ ...value, freshness: "fresh" })),
  edit(catalog, value => ({ ...value, projectId: null })), edit(catalog, value => ({ ...value, domains: {} })),
  edit(catalog, value => ({ ...value, domains: [null] })), edit(catalog, value => ({ ...value, 7: 1, extra: { 2: "b", 1: "a" } })),
  ...[{ layer: "other" }, { name: 1 }, { functionCount: 1.5 }, { functionCount: 7 }, { shard: "../x.json" }, { shard: 1 }, { id: null }]
    .map(patch => edit(catalog, value => ({ ...value, domains: value.domains.map(row => row.id === "zeta" ? { ...row, ...patch } : row) }))),
  edit("zeta", null), edit("zeta", "[]"), edit("zeta", value => ({ ...value, id: "other" })),
  ...[{ anchor: 1 }, { line: "1" }, { comment: undefined }, { comment: "kept" }, { specRefs: [1] }, { specRefs: null }]
    .map(patch => edit("zeta", value => ({ ...value, functions: value.functions.map(row => ({ ...row, ...patch })) }))),
];

async function ask(cache, [kind, ...args]) {
  const run = { domains: store.listPreparedDomains, functions: store.listPreparedFunctions, function: store.findPreparedFunction }[kind];
  try { return { result: await run(cache, ...args) }; }
  catch (error) { return { error: { code: error.code, message: error.message } }; }
}

const base = "/api/projects/demo/map";
const targets = [
  "/domains", "/functions/sales", "/functions/shared", "/functions/shared?layer=program", "/functions/shared?layer=", "/functions/shared?layer=Program",
  "/functions/zeta?limit=2&offset=1", "/functions/zeta?limit=0", "/functions/zeta?limit=", "/functions/zeta?limit=1.5", "/functions/zeta?limit=0x3",
  "/functions/zeta?limit=x", "/functions/zeta?offset=-1", "/functions/zeta?offset=1e1", "/functions/zeta?name=sam&limit=999", "/functions/%C3%81bc",
  "/functions/a%2Fb%22", "/function/dup", "/function/none",
].map(path => base + path).concat("/api/projects/other/map/domains", "/api/projects/other/map/functions/x?layer=no", "/api/projects/other/map/function/x",
  "/api/projects/empty/map/domains", "/api/projects/empty/map/functions/x", "/api/projects/empty/map/function/x");
const calls = [
  ["domains", {}], ["domains", { project: "demo" }], ["domains", { project: "other" }], ["domains", { project: "" }], ["domains", { project: "empty" }],
  ["functions", { domainId: "shared" }], ["functions", { domainId: "shared", layer: "program", limit: 1, offset: 1 }],
  ["functions", { domainId: "zeta", name: "ROUND", project: "demo" }], ["functions", { domainId: "none" }],
  ["function", { anchor: "a1" }], ["function", { anchor: "none", project: "empty" }],
];

// The same files behind the HTTP routes and the MCP tools, with and without a registry.
async function entries(scratch, files) {
  const home = join(scratch, "home"), addedAt = "2026-01-02T03:04:05.000Z";
  await mkdir(home, { recursive: true });
  const registry = { version: 1, selected: "demo", projects: ["demo", "empty"].map(id => ({ id, name: id, rootPath: join(scratch, "repo"), addedAt })) };
  await writeFile(join(home, "projects.json"), JSON.stringify(registry));
  const manager = await ProjectManager.load({ homeDir: home });
  for (const [name, text] of Object.entries(files)) {
    const file = join(manager.cache.dirFor("demo"), "domain-locator", name);
    await mkdir(dirname(file), { recursive: true });
    await writeFile(file, text);
  }
  const http = [], tools = [];
  for (const source of [manager, null]) {
    const app = new Hono();
    mountWebCacheRoutes(app, { manager: source });
    for (const target of source ? targets : [targets[0], targets[1], targets[17]]) {
      const response = await app.request(target);
      http.push({ manager: source !== null, target, status: response.status, body: await response.json() });
    }
    const handlers = createHandlers(source ?? { repoPath: scratch });
    for (const [tool, args] of source ? calls : [calls[0], calls[5], calls[9]]) {
      const answer = await handlers["anatomia.map." + tool](args).then(result => ({ result }), error => ({ error: error.message }));
      tools.push({ manager: source !== null, tool: "anatomia.map." + tool, args, ...answer });
    }
  }
  return { http, tools };
}

async function dump(scratch) {
  const root = join(scratch, "repo");
  for (const [file, text] of Object.entries(sources)) {
    await mkdir(dirname(join(root, file)), { recursive: true });
    await writeFile(join(root, file), text);
  }
  const place = row => ({ ...row, sourceRange: { ...row.sourceRange, filePath: row.sourceRange.filePath.replace("<root>", root) } });
  const ctx = { repoPath: root, functions: functions.map(place) };
  const { comments, unavailable } = await readLocatorComments(ctx);
  const build = buildDomainLocator(ctx, business, programs, comments);
  const plain = buildDomainLocator(ctx, business, programs);
  const cache = join(scratch, "cache");
  await store.writeDomainLocator(cache, "demo", "f".repeat(64), "2026-01-02T03:04:05.000Z", build);
  const dir = join(cache, "domain-locator");
  const files = {};
  for (const name of (await readdir(dir, { recursive: true })).sort()) {
    if (name.endsWith(".json")) files[name.replaceAll("\\", "/")] = await readFile(join(dir, name), "utf8");
  }
  const cases = [];
  for (const query of queries) cases.push({ query, ...await ask(cache, query) });
  const shard = generation + "/" + JSON.parse(files[catalog]).domains.find(row => row.id === "zeta").shard;
  for (const { file, change } of broken) {
    const target = file === "zeta" ? shard : file, before = files[target];
    const text = typeof change === "function" ? JSON.stringify(change(JSON.parse(before))) : change;
    if (text === null) await unlink(join(dir, target));
    else await writeFile(join(dir, target), text);
    for (const query of [["domains"], ["functions", "zeta"], ["function", "x1"]]) {
      cases.push({ file: target, text, query, ...await ask(cache, query) });
    }
    await writeFile(join(dir, target), before);
  }
  const twice = { domains: [build.domains[0], build.domains[0]] };
  const duplicate = await store.writeDomainLocator(join(scratch, "twice"), "demo", "", "", twice).then(() => null, error => error.message);
  return {
    generation, sources, functions, business, program: programs, comments: [...comments].sort(),
    unavailable: unavailable.map(text => text.replaceAll(root, "<root>")).sort(),
    build, uncommented: plain.domains.map(row => row.functions.map(item => item.comment)), files, cases, duplicate,
    ...await entries(scratch, files),
  };
}

const scratch = await mkdtemp(join(tmpdir(), "anatomia-locator-"));
try {
  const bytes = JSON.stringify(await dump(scratch), null, 1) + "\n";
  if (check) {
    if (await readFile(out, "utf8") !== bytes) throw new Error("Golden differs: " + out);
  } else {
    await mkdir(dirname(out), { recursive: true });
    await writeFile(out, bytes);
  }
} finally {
  await rm(scratch, { recursive: true, force: true });
}
// The MCP module keeps handles open.
process.exit();
