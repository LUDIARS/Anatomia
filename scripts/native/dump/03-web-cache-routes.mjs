// Node 22 is the oracle for the answers and refusals of the routes over a prepared cache.
import { mkdir, mkdtemp, readFile, readdir, realpath, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { Hono } from "hono";
import { mountWebCacheRoutes } from "../../../dist/adapters/web/routes/web-cache.js";
import { ProjectManager } from "../../../dist/project/manager.js";
import { writeWebCache } from "../../../dist/web-cache/store.js";

const out = fileURLToPath(new URL("../../../native/tests/golden/03/web-cache/routes.json", import.meta.url));
const check = process.argv.includes("--check");
const stamp = "2026-01-02T03:04:05.000Z";
const bundle = {
  graph: { nodes: [1], overview: {} }, "domain-view": { views: [], graphByDomain: { b: 1, 10: 2 } }, "business-domain-view": { domains: [{ id: "会計" }] },
  "program-domain-view": { layers: [] }, "scene-view": { scenes: [{ id: "s" }] }, "access-patterns": [], hotspots: [], "spec-links": [], domains: null,
  "entrypoint-view": { entries: [{ id: "e 1", n: 1 }, { id: "e2" }], nodes: [{ anchor: "a", reachedFrom: ["e 1", "e2"] }, { anchor: "b", reachedFrom: ["e2"] }],
    edges: [{ from: "a", to: "b", onTreeOf: ["e 1"] }, { from: "b", to: "a", onTreeOf: [] }], unrooted: [], diagnostics: [{ entryId: "e 1", kind: "max-depth" }, { kind: "no-entry-detected" }] },
  "scene-modules": { scenes: [], hasScenes: false }, "search-corpus": { entries: [] }, "domain-map": { records: [] },
};
const key = "0123456789abcdef";
const slices = { function: { [key]: { key, nodes: [] } }, class: {} };

const project = (id, path) => ["GET", `/api/projects/${id}/${path}`];
const search = (id, body) => ["POST", `/api/projects/${id}/web/search`, body];
const views = ["scene-view", "entrypoint-graph", "entrypoint-graph/e%201", "business-domain-view", "program-domain-view"];
const requests = [
  ...["demo", "empty", "missing"].flatMap(id => [...views, "web/manifest", "web/domains", "web/domain-view", "web/nothing", `web/graph-slice/function/${key}`,
    `web/graph-slice/class/${key}`, `web/graph-slice/other/${key}`, "web/graph-slice/function/index"].map(path => project(id, path))),
  project("demo", "entrypoint-graph/e2"), project("demo", "entrypoint-graph/none"),
  ["GET", "/api/prepare-jobs"], ["POST", "/api/projects/missing/prepare-web-cache"],
  search("missing", "{}"), search("demo", "{"), search("demo", "null"), search("demo", "[]"), search("demo", "{\"query\":\" \\u3000\"}"), search("demo", "{\"query\":1}"),
  search("empty", "{\"query\":\"pay\"}"), search("demo", "{\"query\":\"  pay \"}"),
];
const single = [...views, "web/manifest", "web/domains", "web/graph-slice/other/x"].map(path => project("demo", path))
  .concat([["GET", "/api/prepare-jobs"], ["POST", "/api/projects/demo/prepare-web-cache"], search("demo", "{")]);

async function dump(root) {
  const home = join(root, "home"), repo = join(root, "repo");
  await mkdir(repo, { recursive: true });
  await mkdir(home);
  await writeFile(join(home, "projects.json"), JSON.stringify({ version: 1, selected: "demo",
    projects: ["demo", "empty"].map(id => ({ id, name: id, rootPath: repo, addedAt: stamp })) }));
  const manager = await ProjectManager.load({ homeDir: home });
  await writeWebCache(manager.cache.dirFor("demo"), "demo", "old", bundle, stamp, slices);
  const web = join(manager.cache.dirFor("demo"), "web"), files = {};
  for (const name of (await readdir(web, { recursive: true })).sort())
    if (name.endsWith(".json")) files[name.replaceAll("\\", "/")] = await readFile(join(web, name), "utf8");
  const app = (owner, model) => {
    const server = new Hono();
    server.onError((_, c) => c.text("Internal Server Error", 500));
    mountWebCacheRoutes(server, { manager: owner, searchLlm: async () => { throw new Error("offline"); }, searchModelId: model });
    return server;
  };
  const ask = async (server, [method, target, body]) => {
    const response = await server.request("http://localhost" + target, { method, ...(body === undefined ? {} : { body }) });
    return { method, target, ...(body === undefined ? {} : { body }), status: response.status, answer: await response.text() };
  };
  const run = async (server, list) => { const rows = []; for (const item of list) rows.push(await ask(server, item)); return rows; };
  const managed = app(manager, "claude-haiku");
  const rows = await run(managed, requests);
  // The files of an older schema count as absent.
  for (const file of ["manifest.json", "scene-view.json"]) await writeFile(join(web, file), "{\"version\":5}");
  const outdated = await run(managed, [project("demo", "web/manifest"), project("demo", "scene-view")]);
  return { files, requests: rows, outdated, stub: await run(app(manager, "stub-llm"), [search("demo", "{"), search("missing", "{}")]),
    single: await run(app(null, "claude-haiku"), single) };
}

const scratch = await realpath(await mkdtemp(join(tmpdir(), "anatomia-web-routes-")));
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
