// Child process. Keep the real HTTP adapter, project manager and queues.
// Only the external model transport is replaced by the replay preload.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { once } from "node:events";
import { mkdirSync } from "node:fs";
import { request } from "node:http";
import { join } from "node:path";
import { setTimeout as delay } from "node:timers/promises";
import { serve } from "@hono/node-server";
import { createApp } from "../../dist/adapters/web/server.js";
import { ProjectManager } from "../../dist/project/manager.js";
import { resolveProviders } from "../../dist/providers/index.js";
import { buildDomainLocator } from "../../dist/web-cache/domain-locator.js";
import { writeDomainLocator } from "../../dist/web-cache/domain-locator-store.js";
import { anchor, date, diff, save, task } from "./entry-fixture.mjs";

const dir = process.env.TMPDIR;
assert.equal(process.cwd(), dir);
assert.equal(process.env.ANATOMIA_HOME, join(dir, "home"));
assert.equal(process.env.ANTHROPIC_BASE_URL, "https://replay.invalid");
const repo = "market";
const other = join(dir, "counter");
mkdirSync(other);
const prefix = "/api/projects/:id";
const params = {
  id: "market", project: "market", entryId: "checkout", anchor, domainId: "market",
  view: "graph", mode: "function",
};
const queries = {
  "/api/request-usage": "?from=2026-01-02&to=2026-01-02",
  "/api/flow/drafts": "?dir=" + encodeURIComponent(join(repo, "spec/domains")),
  "/api/domain-map/search": "?q=checkout", "/api/context": "?project=market&task=checkout",
  [prefix + "/branch-diff"]: "?base=HEAD",
  [prefix + "/source-view/candidates"]: "?domain=market",
  [prefix + "/source-view/content"]: "?file=src/checkout.ts&line=3",
};
const inputs = {
  "/api/verify": { project: "market", diff, session: "market" },
  "/api/integral": { project: "market", entry: { ref: "checkout", scope: "function" } },
  "/api/plan": { task, project: "market", llm: false, map: false },
  "/api/projects": { name: "Counter", rootPath: other },
  "/api/cost-feed": { service: "market", ts: 1000, sessions: [{ sessionId: "sample", calls: 1, inputTokens: 15 }] },
  "/api/flow/draft": { repoPath: repo },
  [prefix + "/spec-config"]: { specDirs: [join(repo, "spec")] },
  [prefix + "/web/search"]: { query: "checkout" },
  [prefix + "/source-view/launch"]: { file: "src/checkout.ts", line: 3 },
  [prefix + "/scenes/sync"]: { confirmSync: true, expectedHead: null },
  [prefix + "/domain-organization/proposals/assignment"]: { anchorId: anchor, domainId: "market" },
  [prefix + "/domain-organization/proposals/reconciliation"]: { inputs: [] },
  [prefix + "/test-suggestions"]: { objective: 42 },
};

const manager = await ProjectManager.load();
process.env.ANATOMIA_WEB_TOKEN = "fixture-only";
const app = createApp(manager, undefined, { providers: resolveProviders() });
const routes = app.routes.filter(r => r.method !== "ALL").map(({ method, path }) => method + " " + path);
assert.equal(routes.length, new Set(routes).size);
const server = serve({ fetch: app.fetch, hostname: "127.0.0.1", port: 0 });
await once(server, "listening");
const port = server.address().port;

function send(method, url, body, authorized) {
  return new Promise((resolve, reject) => {
    const headers = { host: "127.0.0.1:" + port };
    if (authorized) headers.authorization = "Bearer fixture-only";
    if (body !== undefined) headers["content-type"] = "application/json";
    const req = request({ hostname: "127.0.0.1", port, method, path: url, headers }, res => {
      const chunks = [];
      res.on("error", reject);
      res.on("data", buf => chunks.push(buf));
      res.on("end", () => {
        const contentType = res.headers["content-type"];
        const bytes = Buffer.concat(chunks);
        try {
          const payload = contentType?.includes("application/json")
            ? { json: JSON.parse(bytes) }
            : { bytes: bytes.length, sha256: createHash("sha256").update(bytes).digest("hex") };
          resolve({ status: res.statusCode, contentType, ...payload });
        } catch (error) { reject(error); }
      });
    });
    req.on("error", reject);
    req.end(body === undefined ? undefined : JSON.stringify(body));
  });
}

const calls = [];
async function record(key, authorized = true) {
  const [method, path] = key.split(" ");
  const url = path.replace(/:(\w+)/g, (_, field) => {
    const value = method === "DELETE" ? "counter" : params[field];
    assert.ok(value, field);
    return encodeURIComponent(value);
  }) + (queries[path] ?? "");
  const body = method === "POST" || method === "PUT" ? inputs[path] ?? {} : undefined;
  const response = await send(method, url, body, authorized);
  calls.push({ method, path, url, authorized, body, response });
  return response;
}

async function waitForQueue(url) {
  for (let i = 0; i < 600; i++) {
    const { json } = await send("GET", url, undefined, true);
    if (!json.active && json.jobs.length) return;
    await delay(50);
  }
  throw new Error("queue did not finish " + url);
}

try {
  // Sync the scene manifest before preparing views. Record terminal queue
  // snapshots, not an arbitrary number of timing-dependent polling requests.
  const first = [
    "POST " + prefix + "/analyze", "GET /api/analyze-jobs",
    "POST " + prefix + "/scenes/sync", "POST " + prefix + "/prepare-web-cache",
    "GET /api/prepare-jobs", "POST /api/cost-feed", "GET " + prefix + "/web/:view",
  ];
  const last = ["PUT " + prefix + "/spec-config", "POST /api/projects", "DELETE " + prefix];
  const order = [...first, ...routes.filter(key => !first.includes(key) && !last.includes(key)), ...last];
  assert.deepEqual([...order].sort(), [...routes].sort());
  for (const key of order) {
    const res = await record(key);
    if (key === first[6]) params.key = res.json.data.groups[0].key;
    if (key === first[0]) await waitForQueue("/api/analyze-jobs");
    if (key === first[3]) await waitForQueue("/api/prepare-jobs");
    if (key === "GET " + prefix + "/entrypoint-graph" && res.json?.entries?.length) {
      params.entryId = res.json.entries[0].id;
    }
  }
  // The scene-only project has no approved domain catalog. Retain those
  // responses, then publish a second, populated generation via the Node writer.
  const ctx = await manager.getContext("market");
  const program = { layers: [{ domains: [{ id: "market", codeSymbolIds: [anchor], businessDomains: [] }] }] };
  const build = buildDomainLocator(ctx, { domains: [] }, program, new Map());
  assert.equal(build.domains[0].functionCount, 1);
  const fingerprint = createHash("sha256").update(JSON.stringify(build)).digest("hex");
  await writeDomainLocator(manager.cache.dirFor("market"), "market", fingerprint, date, build);
  for (const key of routes.filter(key => key.startsWith("GET " + prefix + "/map/"))) {
    const res = await record(key);
    assert.equal(res.status, 200);
    calls.at(-1).fixture = "populated locator";
  }
  const unauthorized = await record("POST /api/verify", false);
  assert.equal(unauthorized.status, 401);
  save(join(dir, "web.json"), calls);
} finally {
  server.close();
  await once(server, "close");
}
