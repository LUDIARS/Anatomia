// Run after npm run build. The mounted Hono app is the authority, including loop-generated assets.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { Hono } from "hono";

assert.equal(process.versions.node.split(".")[0], "22");
const check = process.argv[2] === "--check";
assert.deepEqual(process.argv.slice(2), check ? ["--check"] : []);
const root = resolve(import.meta.dirname, "../../..");
const tmp = mkdtempSync(join(tmpdir(), "anatomia-http-"));
for (const key of Object.keys(process.env)) {
  if (/^(ANATOMIA_|ANTHROPIC_|CONCORDIA_|VESTIGIUM_|VITEST|NODE_ENV)/.test(key)) delete process.env[key];
}
Object.assign(process.env, {
  HOME: tmp, ANATOMIA_LLM_BACKEND: "stub", ANATOMIA_WEB_TOKEN: "fixture",
  VESTIGIUM_LOGS_DIR: tmp,
});

function output(name, data) {
  const path = join(root, name);
  if (check) assert.equal(readFileSync(path, "utf8"), data, name);
  else {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, data);
  }
}

async function generate() {
  const { createApp } = await import("../../../dist/adapters/web/server.js");
  const { assertBindAllowed } = await import("../../../dist/adapters/web/auth.js");
  const { mountSourceViewRoutes } = await import("../../../dist/adapters/web/routes/source-view.js");
  const { initVestigium, vgShutdown } = await import("../../../dist/obs/vestigium.js");
  const app = createApp({ repoPath: tmp, files: [], domains: [] });
  const routes = app.routes.filter(r => r.method !== "ALL").map(({ method, path }) => [method, path]);
  assert.equal(new Set(routes.map(r => r.join(" "))).size, routes.length);
  const table = routes.map(([method, path]) => {
    assert.match(method, /^[A-Z]+$/);
    assert.match(path, /^\/[a-zA-Z0-9_/.:\-]*$/);
    return '    RouteView{"' + method + '", "' + path + '"},';
  });
  const cases = [];
  async function record(router, method, path, headers = {}, body, remote = "127.0.0.1") {
    const response = await router.request(path, { method, headers, body });
    const text = await response.text();
    const payload = response.status === 200
      ? { sha256: createHash("sha256").update(text).digest("hex") } : { text };
    cases.push({ method, path, headers, remote, body, status: response.status,
      type: response.headers.get("content-type"), ...payload });
  }
  let bindError;
  try { assertBindAllowed("0.0.0.0"); } catch (error) { bindError = error.message; }
  assert.ok(bindError);
  for (const [method, path] of routes) {
    if (path === "/" || path.endsWith(".js")) await record(app, method, path);
  }
  await record(app, "GET", "/%64eeplink-logic.js?ignored=yes");
  for (const method of ["POST", "DELETE", "PUT", "PATCH"]) await record(app, method, "/api/projects");
  await record(app, "POST", "/api/projects", { authorization: "Bearer wrong" });
  await record(app, "POST", "/api/projects", { authorization: "Basic fixture" });
  await record(app, "GET", "/index.html");
  await record(app, "OPTIONS", "/api/projects");
  await record(app, "GET", "/api/projects/");
  const launch = "/api/projects/p/source-view/launch";
  const origin = { host: "localhost:4200", origin: "http://localhost:4200" };
  const body = JSON.stringify({ file: "日本語.ts", line: 7, ignored: "fixture" });
  for (const [remote, headers, requestBody] of [
    ["192.0.2.2", origin, body], ["", origin, body], ["::1", {}, body],
    ["::1", { host: "127.example:4200" }, body],
    ["::1", { host: "example.com", origin: "http://example.com" }, body],
    ["::1", { ...origin, origin: "https://localhost:5000" }, body],
    ["::1", { ...origin, origin: "null" }, body], ["::1", origin, "{"],
    ...["forwarded", "x-forwarded-for", "x-forwarded-host", "x-real-ip", "cf-connecting-ip"]
      .map(key => ["::1", { ...origin, [key]: "fixture" }, body]),
  ]) {
    const local = new Hono();
    mountSourceViewRoutes(local, {}, { remoteAddress: () => remote, env: {} });
    await record(local, "POST", launch, { ...headers, authorization: "Bearer fixture" }, requestBody, remote);
    assert.ok([400, 403].includes(cases.at(-1).status));
  }
  // Hono logs the TypeError from reading null.file before sending its default 500.
  const local = new Hono();
  mountSourceViewRoutes(local, {}, { remoteAddress: () => "::1", env: {} });
  const errors = [];
  const logError = console.error;
  try {
    console.error = error => errors.push(error);
    await record(local, "POST", launch, { ...origin, authorization: "Bearer fixture" }, "null", "::1");
  } finally { console.error = logError; }
  assert.equal(errors.length, 1);
  assert.ok(errors[0] instanceof TypeError);
  assert.equal(cases.at(-1).status, 500);

  initVestigium({ captureConsole: false });
  try {
    await app.request("/private-url?secret=1");
    await app.request("/api/projects", { method: "POST" });
    await app.request("/api/request-usage?from=invalid");
    await app.request("/", { headers: { "X-Anatomia-Caller": "Panel" } });
  } finally { await vgShutdown(); }
  const dir = join(tmp, "anatomia");
  const usage = readdirSync(dir).sort().flatMap(file => readFileSync(join(dir, file), "utf8").trim().split("\n"))
    .filter(Boolean).map(line => JSON.parse(line)).filter(row => row.msg === "anatomia request completed")
    .map(({ ctx: { duration_ms, ...event } }) => event);
  assert.equal(usage.length, 3);
  output("native/src/web/route_table.inc", "// Generated by scripts/native/dump/10-server.mjs\n" + table.join("\n") + "\n");
  output("native/tests/golden/10/server.json", JSON.stringify({ routes, bindError, cases, usage }, null, 2) + "\n");
  console.log(routes.length, "routes,", cases.length, "HTTP comparisons,", usage.length, "request events");
}
try { await generate(); } finally { rmSync(tmp, { recursive: true, force: true }); }
