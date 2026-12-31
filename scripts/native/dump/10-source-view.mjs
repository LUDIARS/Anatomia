// Run after npm run build. Real analysis, real files and the real Hono route. Only the native
// window is not opened: a recording spawn stands in for a viewer that starts.
import assert from "node:assert/strict";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, symlinkSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { Hono } from "hono";

assert.equal(process.versions.node.split(".")[0], "22");
const check = process.argv[2] === "--check";
assert.deepEqual(process.argv.slice(2), check ? ["--check"] : []);
const root = resolve(import.meta.dirname, "../../..");
for (const key of Object.keys(process.env)) if (/^(ANATOMIA_|ANTHROPIC_|VESTIGIUM_)/.test(key)) delete process.env[key];
process.env.ANATOMIA_VESTIGIUM = "0";
process.env.ANATOMIA_LLM_BACKEND = "stub";
const { analyze } = await import("../../../dist/core.js");
const { ProjectManager } = await import("../../../dist/project/manager.js");
const { webContextSourceFrom } = await import("../../../dist/adapters/web/context.js");
const { mountSourceViewRoutes } = await import("../../../dist/adapters/web/routes/source-view.js");
const { countLines } = await import("../../../dist/adapters/web/source-view-target.js");
const { splitSourceLines } = await import("../../../dist/adapters/web/source-view-content.js");

const jp = "src/日本語 フォルダ/画面.ts";
const callers = Array.from({ length: 33 }, (_, i) => `export function caller${i}() { return shared(); }`);
const domain = (name, pathPattern) => JSON.stringify({
  name, description: "画面", presetRules: [], templateRules: [], membership: [{ pathPattern }] });
const files = {
  [jp]: "export function show() {\n  return helper();\n}\nfunction helper() {\n  return shared();\n}\n",
  "src/shared.ts": "export function shared() {\n  return 1;\n}\n",
  "src/callers.ts": 'import { shared } from "./shared";\n' + callers.join("\n") + "\n",
  "src/nested.ts": "export class Panel {\n  open() {\n    function inner() {\n      return 1;\n    }\n    return inner();\n  }\n  again() { return this.again(); }\n}\n",
  "src/crlf.ts": "export function a() {\r\n  return 1;\r}\r\nexport const z = 0;",
  "src/marks.ts": "\ufeff\ufeffexport function marked() { return 1; }\n",
  "src/long.ts": Array.from({ length: 200 }, (_, i) => `export const v${i} = ${i};`).join("\n") + "\n",
  "src/empty.ts": "", "src/changed.ts": "export function before() { return 1; }\n",
  "src/gone.ts": "export const gone = 1;\n", "src/folder.ts": "export const folder = 1;\n",
  "src/large.ts": "export const large = 1;\n", "src/binary.ts": "export const binary = 1;\n",
  "src/link.ts": "export const link = 1;\n", "src/away.ts": "export const away = 1;\n",
  "src/a\\b.ts": "export function slash() { return 1; }\n",
  ".hidden": "not analyzed\n",
  "src/same.ts": "export function second() { return 2; } export function first() { return 1; }\n",
  "spec/domains/view.domain.json": domain("view", "(^|/)src/"),
  "spec/domains/none.domain.json": domain("none", "nowhere"),
};
// Applied after the analysis, so the context still describes the original files.
const changes = [
  ["write", "src/changed.ts", "\nexport function after() { return 2; }\n"], ["remove", "src/gone.ts"],
  ["remove", "src/folder.ts"], ["directory", "src/folder.ts"], ["fill", "src/large.ts", 8 * 1024 * 1024 + 1],
  ["bytes", "src/binary.ts", [0xff, 0xfe, 0, 0x41]], ["remove", "src/link.ts"], ["link", "src/link.ts", "shared.ts"],
  ["remove", "src/away.ts"], ["link", "src/away.ts", "../../outside.txt"],
];
const viewer = { ANATOMIA_TELA_SOURCE_BIN: " viewer.bin ", ANATOMIA_TELA_FONT: "\tmono.ttf\n" };
const local = { host: "localhost:4200", origin: "http://localhost:4200" };

function apply(repo) {
  for (const [kind, name, value] of changes) {
    const path = join(repo, name);
    if (kind === "write") writeFileSync(path, value);
    else if (kind === "bytes") writeFileSync(path, Buffer.from(value));
    else if (kind === "fill") writeFileSync(path, "a".repeat(value));
    else if (kind === "remove") rmSync(path);
    else if (kind === "directory") mkdirSync(path);
    else symlinkSync(value, path);
  }
}

function requests() {
  const list = [];
  const get = (route, query = {}, extra = {}) => list.push({ method: "GET",
    path: "/api/projects/p/source-view/" + route, query: new URLSearchParams(query).toString(), ...extra });
  const launch = (body, extra = {}) => list.push({ method: "POST", path: "/api/projects/p/source-view/launch",
    query: "", headers: local, body: typeof body === "string" ? body : JSON.stringify(body), ...extra });
  for (const domain of ["view", " view ", "none", "missing", "", "  "]) get("candidates", { domain });
  get("candidates");
  get("candidates", { domain: "view" }, { registry: true });
  for (const [file, line] of [
    [jp, 1], [jp, 5], [jp, 6], ["src/shared.ts", 2], ["src/callers.ts", 1], ["src/callers.ts", 9], ["src/nested.ts", 4],
    ["src/nested.ts", 6], ["src/nested.ts", 8], ["src/crlf.ts", 1], ["src/crlf.ts", 4], ["src/crlf.ts", 5],
    ["src/marks.ts", 1], ["src/long.ts", 1], ["src/long.ts", 40], ["src/long.ts", 41], ["src/long.ts", 42],
    ["src/long.ts", 200], ["src/long.ts", 201], ["src/empty.ts", 1], ["src/changed.ts", 2], ["src/gone.ts", 1],
    ["src/folder.ts", 1], ["src/large.ts", 1], ["src/binary.ts", 1], ["src/link.ts", 1], ["src/away.ts", 1],
    ["src/a\\b.ts", 1], [".hidden", 1], ["../outside.txt", 1], ["src/../../outside.txt", 1], [".", 1], ["src/..", 1],
    ["/etc/hostname", 1], ["src/a\0b.ts", 1], ["./src/shared.ts", 1], ["", 1], ["src/shared.ts", ""], ["src/shared.ts", " 2 "],
    ["src/shared.ts", "0x2"], ["src/shared.ts", "two"], ["src/shared.ts", "1.5"], ["src/shared.ts", "-1"],
    ["src/shared.ts", "1e3"], ["src/shared.ts", "9007199254740992"], ["src/shared.ts", "Infinity"],
  ]) get("content", { file, line });
  get("content", { file: "src/shared.ts" });
  get("content", { line: "1" });
  get("content", { file: jp, line: 1 }, { registry: true });
  for (const env of [{}, { ...viewer }, { ...viewer, ANATOMIA_TELA_FONT: " " }, { ...viewer, ANATOMIA_TELA_SOURCE_BIN: "none.bin" },
    { ...viewer, ANATOMIA_TELA_SOURCE_BIN: "repo" }, { ...viewer, ANATOMIA_TELA_FONT: "none.ttf" }]) {
    get("status", {}, { env, headers: local });
    launch({ file: jp, line: 2 }, { env });
  }
  get("status", {}, { env: viewer, headers: local, remote: "203.0.113.20" });
  get("status", {}, { env: viewer, headers: { ...local, "x-forwarded-for": "198.51.100.2" } });
  get("status", {}, { env: viewer, headers: { ...local, origin: "https://other.example" } });
  get("status", {}, { env: viewer });
  for (const size of ["18", " 8 ", "48", "7", "49", "12.5", "0x10", "large", ""]) {
    launch({ file: jp, line: 2 }, { env: { ...viewer, ANATOMIA_TELA_FONT_SIZE: size } });
  }
  const env = viewer;
  launch({ file: "src/changed.ts", line: 2 }, { env });
  for (const acceptStale of [true, "true", 1, null, false]) launch({ file: "src/changed.ts", line: 2, acceptStale }, { env });
  launch({ file: "src/link.ts", line: 1, acceptStale: true }, { env });
  // A real start which the operating system refuses.
  launch({ file: jp, line: 2 }, { env, real: true });
  launch({ file: jp, line: 2 }, { env: { ...viewer, ANATOMIA_TELA_SOURCE_BIN: "./viewer.bin" }, real: true });
  for (const body of [{}, [], "7", '"text"', { file: 1, line: "2" }, { file: jp }, { line: 3 }, { file: jp, line: "2" },
    { file: jp, line: 2.5 }, { file: ".hidden", line: 1, acceptStale: true }, { file: jp, line: 99 }, { file: "src/away.ts", line: 1 }]) launch(body, { env });
  launch({ file: jp, line: 2 }, { registry: true });
  launch([1], { registry: true });
  launch("{", { env });
  launch("null", { env });
  launch({ file: jp, line: 2 }, { env, remote: "203.0.113.20" });
  launch({ file: jp, line: 2 }, { env, headers: { ...local, forwarded: "for=x" } });
  launch({ file: jp, line: 2 }, { env, headers: { host: "other.example", origin: "http://other.example" } });
  return list;
}

const previous = process.cwd();
const base = mkdtempSync(join(tmpdir(), "anatomia-source-view-"));
try {
  process.chdir(base);
  for (const [name, text] of Object.entries(files)) {
    mkdirSync(dirname(join("repo", name)), { recursive: true });
    writeFileSync(join("repo", name), text);
  }
  for (const name of ["outside.txt", "viewer.bin", "mono.ttf"]) writeFileSync(name, "");
  const single = webContextSourceFrom(await analyze("repo", { quiet: true }));
  const registry = webContextSourceFrom(await ProjectManager.load({ homeDir: "home" }));
  apply("repo");
  const calls = [];
  for (const call of requests()) {
    const app = new Hono();
    const starts = [];
    const spawn = (command, args, options) => {
      assert.deepEqual(options, { shell: false, detached: true, stdio: "ignore", windowsHide: false });
      starts.push([command, ...args].map(word => word.replace(base, "<CASE>")));
      return { once: (event, listener) => { if (event === "spawn") queueMicrotask(listener); }, unref() {} };
    };
    mountSourceViewRoutes(app, call.registry ? registry : single, {
      env: call.env ?? {}, remoteAddress: () => call.remote ?? "127.0.0.1", ...(call.real ? {} : { spawn }),
    });
    const logged = console.error;
    if (call.body === "null") console.error = () => {};
    const response = await app.request(call.path + (call.query ? "?" + call.query : ""), { method: call.method, headers: call.headers, body: call.body });
    console.error = logged;
    calls.push({ ...call, starts, status: response.status, type: response.headers.get("content-type"), text: await response.text() });
  }
  const text = ["", "\n", "\r", "\r\n", "a", "a\n", "a\r\nb\rc\n", "a\n\n", "\n\r", "\r\r\n", "a\r"]
    .map(value => ({ value, count: countLines(value), lines: splitSourceLines(value) }));
  const output = JSON.stringify({ files, changes, calls, text }, null, 1) + "\n";
  assert.ok(!output.includes(base));
  const target = join(root, "native/tests/golden/10/source-view.json");
  if (check) assert.equal(readFileSync(target, "utf8"), output);
  else {
    mkdirSync(dirname(target), { recursive: true });
    writeFileSync(target, output);
  }
  console.log(calls.length, "source view requests");
} finally {
  process.chdir(previous);
  rmSync(base, { recursive: true, force: true });
}
