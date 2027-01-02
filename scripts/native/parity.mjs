// Compare the native executables with the recorded Node entry points.
//
//   node scripts/native/parity.mjs --bin native/build/verify [--only cli.find,web] [--verbose]
//
// Needs dist/ (npm run build), which seeds the fixtures exactly as the recorder does. Every
// entry in native/tests/golden/{cli,mcp,web} runs, and the maintenance commands of
// native/tests/golden/02/dev-cli as dev.*. An entry that is not ported yet has an empty
// file in native/tests/parity/pending/. The run fails when any other entry differs, and also
// when a pending entry matches: delete its file in the change that ports it.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { once } from "node:events";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { createServer as listen } from "node:net";
import { join, resolve } from "node:path";
import { tmpdir } from "node:os";
import { createInterface } from "node:readline";
import { setTimeout as delay } from "node:timers/promises";
import { parseArgs } from "node:util";

process.env.ANATOMIA_PARITY = "1";
const { recordings } = await import("./entry-replay.mjs");
const { changes, prepare, snapshot } = await import("./dev-cli.mjs");
const { capture, date, isolated, launch, mask, replayed, root } = await import("./entry-fixture.mjs");

const { values: args } = parseArgs({ options: {
  bin: { type: "string" }, only: { type: "string", default: "" }, verbose: { type: "boolean", default: false },
} });
assert.ok(args.bin, "usage: node scripts/native/parity.mjs --bin <build directory> [--only a,b] [--verbose]");
const suffix = process.platform === "win32" ? ".exe" : "";
const exe = name => resolve(args.bin, name + suffix);
const golden = name => JSON.parse(readFileSync(join(root, "native/tests/golden", name), "utf8"));
const only = args.only.split(",").filter(Boolean);
const wanted = name => !only.length || only.some(prefix => name === prefix || name.startsWith(prefix + "."));
const results = new Map();

// The first difference as a path plus both values. Key order is part of the contract.
function difference(actual, expected, path = "$") {
  if (Object.is(actual, expected)) return null;
  const shape = value => value === null ? "null" : Array.isArray(value) ? "array" : typeof value;
  const show = value => (JSON.stringify(value) ?? "undefined").slice(0, 300);
  if (shape(actual) !== shape(expected) || typeof expected !== "object" || expected === null) {
    if (typeof actual === "string" && typeof expected === "string") {
      let i = 0;
      while (actual[i] === expected[i]) ++i;
      const at = Math.max(0, i - 60);
      return `${path}[${i}]\n    native ${show(actual.slice(at, i + 120))}\n    node   ${show(expected.slice(at, i + 120))}`;
    }
    return `${path}\n    native ${show(actual)}\n    node   ${show(expected)}`;
  }
  const have = Object.keys(actual), want = Object.keys(expected);
  if (JSON.stringify(have) !== JSON.stringify(want)) {
    const missing = want.filter(key => !have.includes(key)), extra = have.filter(key => !want.includes(key));
    if (missing.length || extra.length || !Array.isArray(expected)) {
      return `${path} keys\n    native ${show(have)}\n    node   ${show(want)}`;
    }
  }
  for (const key of want) {
    const found = difference(actual[key], expected[key], path + (Array.isArray(expected) ? `[${key}]` : `.${key}`));
    if (found) return found;
  }
  return null;
}

function report(name, problem) {
  const known = results.get(name);
  if (known === undefined || known === null) results.set(name, problem);
}

// The model provider, over real HTTP. Recorded names must arrive in the recorded order.
const served = [];
const replay = createServer((request, response) => {
  const chunks = [];
  request.on("data", chunk => chunks.push(chunk));
  request.on("end", () => {
    let item;
    try {
      const prompt = JSON.parse(Buffer.concat(chunks)).messages[0].content;
      const text = typeof prompt === "string" ? prompt : prompt.map(part => part.text).join("");
      if (request.method === "POST" && request.url === "/v1/messages" && request.headers["x-api-key"] === "fixture-only") {
        item = recordings.find(([, marker]) => text.includes(marker));
      }
    } catch { /* reported as an unknown request below */ }
    served.push(item ? item[0] : `unrecorded ${request.method} ${request.url}`);
    response.writeHead(item ? 200 : 400, { "content-type": "application/json" });
    response.end(JSON.stringify(item
      ? { content: [{ type: "text", text: JSON.stringify(item[2]) }], usage: { input_tokens: 32, output_tokens: 16 } }
      : { error: { message: "no recording" } }));
  });
});
replay.listen(0, "127.0.0.1");
await once(replay, "listening");
const provider = `http://127.0.0.1:${replay.address().port}`;

function native(box, name) {
  return { ...box, exe: exe(name), env: { ...box.env, ANTHROPIC_BASE_URL: provider } };
}

async function commands() {
  for (const file of readdirSync(join(root, "native/tests/golden/cli")).filter(f => f.endsWith(".json")).sort()) {
    const command = file.slice(0, -5), name = "cli." + command;
    if (!wanted(name)) continue;
    const loaded = golden("cli/" + file);
    for (const expected of Array.isArray(loaded) ? loaded : [loaded]) {
      served.length = 0;
      let platformOutput;
      const actual = await isolated(async box => {
        // The Node crash diagnostic includes a platform-specific libuv errno and path.
        // Compare the same fixture with Node on Windows so those fields are checked verbatim.
        // The trace plan follows the host's directory iteration order.
        const hostReference = command === "trace" && expected.mode === "json";
        const repoError = command === "domain-review" &&
          expected.mode === "runtime-error" && expected.argv.includes("--repo");
        if (process.platform === "win32" && (hostReference || repoError)) {
          platformOutput = await capture(box, "bin/anatomia.mjs", expected.argv, expected.stdin);
          assert.deepEqual(replayed(box.dir), expected.responses);
          assert.equal(platformOutput.exitCode, expected.exitCode);
        }
        if (command === "cache-stats") {
          const events = [false, true].map(hit => JSON.stringify({
            kind: "get", ts: 1000, session: "market", ns: "card", hit, key: "a".repeat(64),
          }));
          writeFileSync(join(box.dir, "events.jsonl"), events.join("\n") + "\n");
        }
        return capture(native(box, "anatomia"), "", expected.argv, expected.stdin).catch(error => ({ crash: String(error) }));
      }, command === "pr-review" ? "diff" : false);
      const { stdout, stderr, exitCode, responses } = expected;
      const want = { stdout, stderr, exitCode, ...platformOutput, responses };
      // Node appends the error object to an uncaught exception. Its message is the contract.
      if (command === "web" && expected.mode === "invalid") want.stderr = stderr.split("\n")[0].replace(/ \{$/, "") + "\n";
      const problem = difference({ ...actual, responses: [...served] }, want, expected.argv.join(" "));
      report(name, problem);
    }
  }
}

// The maintenance scripts, including every file which they create, change or delete.
async function maintenance() {
  const base = join(root, "native/tests/golden/02/dev-cli");
  for (const command of readdirSync(base).sort()) {
    const name = "dev." + command;
    if (!wanted(name)) continue;
    for (const variant of readdirSync(join(base, command)).sort()) {
      const read = key => golden(`02/dev-cli/${command}/${variant}/${key}.json`);
      served.length = 0;
      const actual = await isolated(async box => {
        const { argv, env } = prepare(box, command, variant);
        const before = snapshot(box, command);
        Object.assign(box.env, env);
        const result = await capture(native(box, "anatomia"), "", [command, ...argv]).catch(error => ({ crash: String(error) }));
        return { ...result, ...changes(before, snapshot(box, command)) };
      });
      const want = { responses: read("input").responses };
      for (const key of ["stdout", "stderr", "exitCode", "created", "updated", "deleted"]) want[key] = read(key);
      report(name, difference({ responses: [...served], ...actual }, want, variant));
    }
  }
}

const routeName = ({ method, path }) => "web." + (method + path).replaceAll(/[^A-Za-z0-9-]+/g, "_").replace(/_$/, "");

async function freePort() {
  const probe = listen();
  probe.listen(0, "127.0.0.1");
  await once(probe, "listening");
  const { port } = probe.address();
  probe.close();
  await once(probe, "close");
  return port;
}

async function routes(box, { calls }) {
  const port = await freePort();
  const served = native({ ...box, env: { ...box.env, ANATOMIA_WEB_TOKEN: "fixture-only", ANATOMIA_IDLE_SHUTDOWN_MS: "60000" } }, "anatomia");
  const child = launch(served, "", ["web", "--port", String(port)]);
  const closed = once(child, "close");
  const stderr = [];
  child.stderr.on("data", chunk => stderr.push(chunk));
  const send = async (method, url, body, authorized) => {
    const headers = authorized ? { authorization: "Bearer fixture-only" } : {};
    if (body !== undefined) headers["content-type"] = "application/json";
    const response = await fetch(`http://127.0.0.1:${port}${url}`, {
      method, headers, body: body === undefined ? undefined : JSON.stringify(body), signal: AbortSignal.timeout(60_000),
    });
    const bytes = Buffer.from(await response.arrayBuffer());
    const contentType = response.headers.get("content-type");
    if (contentType?.includes("application/json")) {
      const text = mask(bytes.toString("utf8"), box.dir).replaceAll(/\b(analysis|job)-(\d+)-\d{13}\b/g, "$1-$2-<TIME>");
      return { status: response.status, contentType, json: JSON.parse(text) };
    }
    return { status: response.status, contentType, bytes: bytes.length, sha256: createHash("sha256").update(bytes).digest("hex") };
  };
  const idle = async url => {
    for (let i = 0; i < 200; i++) {
      const { status, json } = await send("GET", url, undefined, true);
      if (status !== 200 || (!json.active && json.jobs?.length)) return;
      await delay(50);
    }
  };
  try {
    for (let i = 0; i < 200; i++) {
      if (await send("GET", "/deeplink-logic.js", undefined, true).catch(() => null)) break;
      assert.equal(child.exitCode, null, "the native web server exited: " + Buffer.concat(stderr));
      await delay(25);
    }
    let populated = false;
    for (const call of calls) {
      if (call.fixture && !populated) {
        populated = true;
        await populate(box);
      }
      const body = call.body && JSON.parse(JSON.stringify(call.body).replaceAll("<CASE>", box.dir.replaceAll("\\", "/")));
      const actual = await send(call.method, call.url, body, call.authorized).catch(error => ({ crash: String(error) }));
      report(routeName(call), difference(actual, call.response, `${call.method} ${call.url}`));
      if (call.path.endsWith("/analyze") && actual.status === 202) await idle("/api/analyze-jobs");
      if (call.path.endsWith("/prepare-web-cache") && actual.status === 202) await idle("/api/prepare-jobs");
    }
  } finally {
    child.kill();
    await closed;
    if (args.verbose && stderr.length) console.error(Buffer.concat(stderr).toString());
  }
}

// The same second locator generation as entry-http.mjs, by the Node writer, on the shared home.
async function populate(box) {
  const { ProjectManager } = await import("../../dist/project/manager.js");
  const { buildDomainLocator } = await import("../../dist/web-cache/domain-locator.js");
  const { writeDomainLocator } = await import("../../dist/web-cache/domain-locator-store.js");
  const { anchor } = await import("./entry-fixture.mjs");
  const before = process.cwd();
  process.chdir(box.dir);
  try {
    const manager = await ProjectManager.load({ homeDir: box.env.ANATOMIA_HOME });
    const program = { layers: [{ domains: [{ id: "market", codeSymbolIds: [anchor], businessDomains: [] }] }] };
    const build = buildDomainLocator(await manager.getContext("market"), { domains: [] }, program, new Map());
    const fingerprint = createHash("sha256").update(JSON.stringify(build)).digest("hex");
    await writeDomainLocator(manager.cache.dirFor("market"), "market", fingerprint, date, build);
  } finally {
    process.chdir(before);
  }
}

async function tools(box, { messages }) {
  const temp = join(box.dir, "mcp");
  mkdirSync(temp);
  const child = launch(native({ ...box, env: { ...box.env, TMPDIR: temp } }, "anatomia-mcp"), "", []);
  const closed = once(child, "close");
  child.stdin.on("error", () => {});
  child.stderr.on("data", chunk => { if (args.verbose) process.stderr.write(chunk); });
  const lines = createInterface({ input: child.stdout })[Symbol.asyncIterator]();
  let ended = false;
  for (const { request, response } of messages) {
    const call = request.method === "tools/call" ? request.params.name.replace("anatomia.", "") : request.method;
    const name = "mcp." + call.replaceAll("/", ".");
    child.stdin.write(JSON.stringify(request).replaceAll("<CASE>", box.dir.replaceAll("\\", "/")) + "\n");
    if (!response) continue;
    const line = ended ? { done: true } : await Promise.race([lines.next(), delay(60_000, { done: true }, { ref: false })]);
    if (line.done) {
      ended = true;
      report(name, "no response");
      continue;
    }
    let actual;
    try { actual = JSON.parse(mask(line.value, box.dir)); } catch { actual = line.value; }
    report(name, difference(actual, response, name));
  }
  child.stdin.end();
  const [code] = await closed;
  report("mcp.exit", code === 0 ? null : `exit ${code}`);
}

async function serverReference() {
  const web = golden("web/routes.json");
  const mcp = golden("mcp/stdio.json");
  if (process.platform !== "win32") return { web, mcp };

  // Obtain paths, directory order and native errors from Node on the same host.
  const directory = mkdtempSync(join(tmpdir(), "anatomia-parity-reference-"));
  try {
    const { servers } = await import("./entry-servers.mjs");
    await servers(directory);
    const read = name => JSON.parse(readFileSync(join(directory, name), "utf8"));
    const actualWeb = read("web/routes.json");
    const actualMcp = read("mcp/stdio.json");
    const webOperations = calls => calls.map(({ method, path, authorized }) => [method, path, authorized]);
    const mcpOperations = messages => messages.map(({ request, response }) => [
      request.method, request.id, request.params?.name, response !== undefined,
    ]);
    assert.deepEqual(webOperations(actualWeb.calls), webOperations(web.calls));
    const assets = calls => calls.filter(({ path }) => path === "/" || path.endsWith(".js"));
    assert.deepEqual(assets(actualWeb.calls), assets(web.calls));
    assert.deepEqual(mcpOperations(actualMcp.messages), mcpOperations(mcp.messages));
    assert.deepEqual(actualWeb.responses, web.responses);
    assert.deepEqual(actualMcp.responses, mcp.responses);
    return { web: actualWeb, mcp: actualMcp };
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
}

try {
  if (!only.length || only.some(name => name.startsWith("cli"))) await commands();
  if (!only.length || only.some(name => name.startsWith("dev"))) await maintenance();
  if (!only.length || only.some(name => name.startsWith("web") || name.startsWith("mcp"))) {
    // MCP reads the registry, scene projection and locator which the Web calls leave behind.
    const reference = await serverReference();
    await isolated(async box => {
      box.cwd = box.dir;
      mkdirSync(join(box.dir, "counter"));
      await routes(box, reference.web);
      if (!only.length || only.some(name => name.startsWith("mcp"))) await tools(box, reference.mcp);
    }, "server");
  }
} finally {
  replay.close();
}

const pending = new Set(readdirSync(join(root, "native/tests/parity/pending")).filter(name => name !== "README.md"));
let failed = 0, matched = 0, waiting = 0;
for (const [name, problem] of [...results].sort(([a], [b]) => a < b ? -1 : 1)) {
  if (!wanted(name)) continue;
  const expected = pending.has(name);
  if (!problem) ++matched;
  else if (expected) ++waiting;
  if (problem ? !expected : expected) {
    ++failed;
    console.log(problem ? `FAIL ${name}\n  ${problem}` : `READY ${name}: matches Node. Delete native/tests/parity/pending/${name}`);
  } else if (problem && (args.verbose || only.length)) {
    console.log(`pending ${name}\n  ${problem}`);
  }
}
if (!only.length) for (const name of pending) if (!results.has(name)) {
  ++failed;
  console.log(`STALE native/tests/parity/pending/${name} names no entry`);
}
console.log(`${matched} match Node, ${waiting} pending, ${failed} unexpected`);
process.exitCode = failed ? 1 : 0;
assert.ok(existsSync(exe("anatomia")));
