// Asks the Node server for every branch of the integral, pattern, cost, cache and data routes.
import { chmodSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { createApp } from "../../../dist/adapters/web/server.js";
import { analyze } from "../../../dist/core.js";
import { _resetCostFeed } from "../../../dist/cost/feed.js";
import { cardsFromDomains, traceSourceFromEvents } from "../../../dist/dynamic/record/ingest.js";
import { ProjectManager } from "../../../dist/project/manager.js";
import { isolated, mask, projectRecord } from "../entry-fixture.mjs";

const args = process.argv.slice(2);
if (process.versions.node.split(".")[0] !== "22" || args.length > 1 || (args.length && args[0] !== "--check")) {
  throw new Error("usage: Node 22 scripts/native/dump/07-web.mjs [--check]");
}
const golden = resolve(import.meta.dirname, "../../../native/tests/golden/07/web.json");
const checkout = "f700f5d85a3c74a0", fee = "214d227759a8fecb";

const get = path => ({ method: "GET", path });
const post = (path, body) => ({ method: "POST", path, body: typeof body === "string" ? body : JSON.stringify(body) });
const search = body => post("/api/integral", body);
const entry = { ref: "checkout", scope: "function" };
const sync = post("/api/projects/market/scenes/sync", { confirmSync: true, expectedHead: null });

const reads = [
  "/api/graph", "/api/graph?project=market", "/api/graph?project=none", "/api/metrics", "/api/metrics?project=none",
  "/api/domains", "/api/domains?project=none", "/api/trace/timeline", "/api/trace/timeline?window=1",
  "/api/trace/timeline?window=0", "/api/trace/timeline?window=x", "/api/trace/timeline?window=",
  "/api/trace/timeline?window=-1", "/api/trace/timeline?window=2.9ms", "/api/trace/active",
  "/api/trace/active?project=none", "/api/trace/where", "/api/trace/where?project=none",
  "/api/projects/market/access-patterns", "/api/projects/none/access-patterns",
  "/api/projects/market/modules", "/api/projects/none/modules",
].map(get);

const refused = [
  "", "{", "null", "3", '"text"', "[]", {}, { entry: null }, { entry: {} }, { entry: { ref: 3, scope: "function" } },
  { entry: { ref: " \t", scope: "function" } }, { entry: { ref: "checkout" } }, { entry: { ref: "checkout", scope: "file" } },
  { entry: { ref: "checkout", scope: 1 } }, { entry, project: "none" }, { entry, project: "" },
];
const answered = [
  { entry }, "\ufeff" + JSON.stringify({ entry }), { entry, project: "market" }, { entry, project: 7 }, { entry, session: 5, judge: "yes" },
  { entry: { ref: "nothing", scope: "function" } }, { entry: { ref: "market", scope: "domain" } },
  { entry: { ref: "market", scope: "scene" } }, { entry: { ref: "src/checkout.ts:3", scope: "function" } },
  ...[null, 5, "wide", [], {}, { maxHops: 0 }, { maxHops: "1" }, { maxHops: null, note: true }, { maxHops: [2] }, { maxHops: {} },
    { maxNodes: 1 }, { maxNodes: false }, { climb: "function" }, { climb: "module" }, { climb: "scene-adjacent" }, { climb: "far" },
    { climb: 2 }, { budgetMs: -1, climb: "function" }].map(range => ({ entry, range })),
  '{"range":{"b":1,"2":0,"1":{"z":0,"0":1}},"entry":{"scope":"function","ref":"checkout"}}',
  ...[null, 5, "text", [], {}, { seedAnchors: [fee, "other", 3] }, { seedAnchors: "ab" }, { seedAnchors: 5 }, { seedAnchors: null },
    { seedAnchors: {} }, { knownDomains: ["market"] }, { knownDomains: true }, { knownScenes: ["scene"] }, { knownScenes: 1 },
    { extra: [1, { b: 2, 0: 3 }] }].map(graph => ({ entry, graph })),
];

const row = { sessionId: " s-1 ", model: "opus", backend: "cli", calls: 2, inputTokens: 10, outputTokens: 4, cacheReadTokens: 1,
  cacheCreationTokens: 3, costUsd: 0.25, extra: true };
const costs = [
  ...["", "{", "null", "[]", "1", {}, { service: 3 }, { service: "  " }, { service: "a" }, { service: "a", sessions: {} },
    { service: "a", ts: 5, sessions: [null, 3, {}, { sessionId: "" }, { sessionId: 4 }] },
    { service: " a ", ts: 5, sessions: [row, { sessionId: "s-2", model: null, calls: "2", costUsd: null }] },
      { service: "a", ts: 6, sessions: [{ sessionId: "s-3", inputTokens: -1.5 }] },
    { service: "b", ts: 9.5, sessions: [row, { ...row, calls: 5 }] }].map(body => post("/api/cost-feed", body)),
  get("/api/cost-feed"),
];

const events = [
  { kind: "get", ts: 1, session: "a", ns: "card", hit: true, key: "k" }, { kind: "get", ts: 2, session: "b", ns: "analysis", hit: false, key: "k" },
  { kind: "llm", ts: 3, session: "a", model: "m", usage: { inputTokens: 100, outputTokens: 20, cacheReadTokens: 5, cacheCreationTokens: 1 } },
  { kind: "other" },
].map(event => JSON.stringify(event)).join("\n") + "\nbroken\n";
const stats = ["", "?session=a", "?session=none", "?session=", "?session=a%20b"].map(query => get("/api/cache-stats" + query));

const reply = JSON.stringify({ sufficientScope: "function", keepAnchors: [checkout], keepDomains: [], confidence: 1, reason: "十分" });
const claude = (text, exit = 0) => `#!/bin/sh\ncat > /dev/null\ncat <<'REPLY'\n${text}\nREPLY\nexit ${exit}\n`;
const judge = {
  ANATOMIA_LLM_BACKEND: "claude-cli", ANATOMIA_CLAUDE_BIN: "<CASE>/claude.sh", ANATOMIA_CACHE_DIR: "<CASE>/llm-cache",
};
const judged = [{ entry, judge: true, session: "s" }, { entry, judge: true }, { entry, judge: 1 }, { entry, judge: true, graph: { seedAnchors: 1 } }];

// Two frames. The second leaves one function active when it ends.
const trace = [
  { type: "frame_begin", frameId: 1, timestampUs: 0 }, { type: "zone_enter", anchorId: fee, timestampUs: 1 },
  { type: "zone_exit", anchorId: fee, timestampUs: 4 }, { type: "frame_end", frameId: 1, timestampUs: 5 },
  { type: "frame_begin", frameId: 2, timestampUs: 6 }, { type: "zone_enter", anchorId: checkout, timestampUs: 7 },
  { type: "zone_enter", anchorId: "other", timestampUs: 8 }, { type: "zone_exit", anchorId: "other", timestampUs: 9 },
  { type: "frame_end", frameId: 2, timestampUs: 12 },
];

const cases = [
  { name: "registry", requests: [get("/api/analysis-cache"), ...reads, search({ entry }), sync, ...[...refused, ...answered].map(search),
    get("/api/projects/market/modules"), get("/api/analysis-cache")] },
  { name: "stale scenes", requests: [sync, search({ entry })], edit: { "market/src/fee.c": "int fee(int value) { return value; }\n" }, after: 1 },
  { name: "single analysis", single: true, trace, requests: [...reads, ...[...refused, ...answered.slice(0, 9)].map(search), get("/api/analysis-cache")] },
  { name: "cost in memory", requests: [get("/api/cost-feed"), ...costs] },
  { name: "cost in a file", env: { ANATOMIA_COST_LOG: "<CASE>/cost.jsonl" }, files: { "cost.jsonl": '{"service":"old","sessionId":"x"}\nbroken\n' }, requests: costs },
  { name: "no transcript", requests: stats },
  { name: "transcript", env: { ANATOMIA_CACHE_LOG: "<CASE>/events.jsonl" }, files: { "events.jsonl": events }, requests: stats },
  { name: "missing transcript", env: { ANATOMIA_CACHE_LOG: "<CASE>/none.jsonl" }, requests: stats },
  { name: "judge", env: judge, single: true, files: { "claude.sh": claude(JSON.stringify({ type: "result", result: reply })) }, requests: judged.map(search) },
  { name: "failing judge", env: judge, single: true, files: { "claude.sh": claude("limit", 2) }, requests: judged.map(search) },
];

function put(dir, files) {
  for (const [name, text] of Object.entries(files ?? {})) {
    mkdirSync(dirname(join(dir, name)), { recursive: true });
    writeFileSync(join(dir, name), text);
    if (name.endsWith(".sh")) chmodSync(join(dir, name), 0o755);
  }
}

async function record({ name, single = false, env = {}, files = {}, edit, after, trace: events = [], requests }) {
  return isolated(async box => {
    for (const key of Object.keys(process.env)) if (/^(ANATOMIA|ANTHROPIC)_/.test(key)) delete process.env[key];
    Object.assign(process.env, { ANATOMIA_VESTIGIUM: "0", ANATOMIA_HOME: box.env.ANATOMIA_HOME });
    for (const [key, value] of Object.entries(env)) process.env[key] = value.replaceAll("<CASE>", box.dir);
    put(box.dir, files);
    _resetCostFeed();
    // The answers hold hashes of the project's path, so it has to be the same in every run.
    process.chdir(box.dir);
    writeFileSync(join(box.env.ANATOMIA_HOME, "projects.json"), JSON.stringify(projectRecord("market")));
    const source = single ? await analyze("market") : await ProjectManager.load();
    const cards = cardsFromDomains(single ? source.domains : []);
    const app = createApp(source, traceSourceFromEvents(events, cards));
    const rows = [];
    for (const [index, { method, path, body }] of requests.entries()) {
      if (index === after) put(box.dir, edit);
      const init = { method, body, headers: body === undefined ? {} : { "content-type": "application/json" } };
      const response = await app.request("http://127.0.0.1" + path, init);
      const text = mask(await response.text(), box.dir);
      // The sync belongs to another port. Only its effect matters here.
      rows.push(path === sync.path ? { method, path, body, status: response.status }
        : { method, path, body, status: response.status, type: response.headers.get("content-type"), text });
    }
    return { name, single, env, files, edit, after, trace: events, requests: rows };
  });
}

// An uncaught exception reaches Hono's default handler, which prints it.
console.error = () => {};
const start = process.cwd();
const recorded = [];
for (const item of cases) recorded.push(await record(item));
process.chdir(start);
const bytes = Buffer.from(JSON.stringify(recorded) + "\n");
if (args.length) {
  if (!readFileSync(golden).equals(bytes)) throw new Error("Node mismatch in web.json");
} else {
  mkdirSync(dirname(golden), { recursive: true });
  writeFileSync(golden, bytes);
}
console.log("web.json", bytes.length, "bytes");
