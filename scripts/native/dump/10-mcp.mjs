// Run after npm run build. Records what the Node MCP server answers to well-formed and malformed
// lines, for a registry without projects. Answers of the tools themselves are in golden/mcp.
import assert from "node:assert/strict";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { PassThrough } from "node:stream";
import { setImmediate as tick } from "node:timers/promises";
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";

assert.equal(process.versions.node.split(".")[0], "22");
const check = process.argv[2] === "--check";
assert.deepEqual(process.argv.slice(2), check ? ["--check"] : []);
const file = join(resolve(import.meta.dirname, "../../.."), "native/tests/golden/10/mcp.json");
const home = mkdtempSync(join(tmpdir(), "anatomia-mcp-"));
for (const key of Object.keys(process.env)) if (/^(ANATOMIA_|VESTIGIUM_)/.test(key)) delete process.env[key];
Object.assign(process.env, { HOME: home, ANATOMIA_VESTIGIUM: "0" });

const request = (method, params, more = {}) => ({ jsonrpc: "2.0", id: 1, method, ...(params === undefined ? {} : { params }), ...more });
const call = (name, args, more = {}) => request("tools/call", { name, ...(args === undefined ? {} : { arguments: args }), ...more });
const client = { name: "a", version: "1" };
const initialize = (capabilities, clientInfo = client, protocolVersion = "2025-06-18") =>
  request("initialize", { protocolVersion, capabilities, clientInfo });
const task = "io.modelcontextprotocol/related-task";

const lines = [
  "garbage", "", " ", "{}", "[]", "null", "3", '{"jsonrpc":"2.0"}', '\ufeff{"jsonrpc":"2.0","id":1,"method":"ping"}',
  '{"jsonrpc":"2.0","id":1,"method":"ping"}\r', ' {"jsonrpc":"2.0","id":1.0,"method":"ping"} ',
  '{"jsonrpc":"1.0","id":1,"method":"ping","jsonrpc":"2.0"}', '[{"jsonrpc":"2.0","id":1,"method":"ping"}]',
  { jsonrpc: "1.0", id: 1, method: "ping" }, { jsonrpc: "2.0", id: 1, method: 3 }, { jsonrpc: "2.0", id: 1, result: {} },
  { jsonrpc: "2.0", id: 1, error: { code: 1, message: "m" } }, { jsonrpc: "2.0", method: "ping" }, { jsonrpc: "2.0", method: "nope" },
  ...[1.5, null, true, 9007199254740992, -7, 0, "", "あ\n", []].map(id => ({ ...request("ping"), id })),
  request("ping", undefined, { extra: 1 }), request("nope"), request("prompts/list"), request("resources/list"),
  request("logging/setLevel", { level: "info" }), request("tasks/get", { taskId: "a" }),
  ...[[], null, 3, {}, { a: 3 }, { _meta: 3 }, { _meta: null }, { _meta: {} }, { _meta: { x: 1, progressToken: "p" } },
    { _meta: { progressToken: 1.5 } }, { _meta: { progressToken: null } }, { _meta: { [task]: {} } }, { _meta: { [task]: 1 } },
    { _meta: { [task]: { taskId: "t" } } }, { task: {} }, { task: { ttl: 1 } }, { task: { ttl: "1" } }, { task: null }].map(params => request("ping", params)),
  request("tools/list"), request("tools/list", {}), request("tools/list", { cursor: "a" }), request("tools/list", { cursor: 4 }),
  request("initialize"), request("initialize", {}), initialize({}), initialize({}, client, "1999-01-01"), initialize({}, client, 7),
  ...["2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05", "2024-10-07"].map(version => initialize({}, client, version)),
  ...[3, [], null, { zzz: 1 }, { roots: 4, sampling: [] }, { roots: { listChanged: 1 } }, { sampling: { context: 1, tools: {} } },
    { sampling: { context: [], tools: null } }, { elicitation: {} }, { elicitation: 3 }, { elicitation: [] }, { elicitation: { form: {}, url: 1 } },
    { elicitation: { form: 3 } }, { elicitation: { form: { applyDefaults: "a" } } }, { experimental: 3 }, { experimental: { b: 1, a: {}, c: null } },
    { extensions: { "x/y": 1 } }, { tasks: 3 }, { tasks: { list: 3, cancel: {}, requests: { sampling: { createMessage: 1 }, elicitation: 3, z: 1 } } },
  ].map(capabilities => initialize(capabilities)),
  ...[3, null, {}, { name: 1, version: 2, title: 3, websiteUrl: 4, description: 5, icons: 6 }, { ...client, icons: [] },
    { ...client, icons: [3, {}, { src: "a", sizes: "b", theme: "c", mimeType: 1 }, { src: "a", sizes: [1, "2"], theme: "dark" }] },
    { ...client, x: 1 }].map(info => initialize({}, info)),
  request("tools/call"), request("tools/call", {}), request("tools/call", { name: 4, arguments: [] }), request("tools/call", { name: "a", arguments: null }),
  request("tools/call", { task: 3, name: 1 }), call("anatomia.projects.list", {}, { task: { ttl: 1 } }), call("nope", {}), call("nope"),
  call("anatomia.find"), call("anatomia.find", {}), call("anatomia.find", { name: 4 }), call("anatomia.find", { name: null, project: [], mode: "x", limit: 0 }),
  ...[1.5, -1.5, 0, -3, 1e300, -1e300, "3", null, true, 9007199254740992, -9007199254740992, 9007199254740991].map(limit => call("anatomia.find", { name: "a", project: "none", limit })),
  ...[-1, -0.5, 0, -1e300, {}].map(offset => call("anatomia.map.functions", { domainId: "d", project: "none", offset })),
  ...[3, null, "exact", "prefix", "substring", ""].map(mode => call("anatomia.find", { name: "a", project: "none", mode })),
  call("anatomia.map.functions", { domainId: true, offset: -1, layer: "z", limit: null }), call("anatomia.map.functions", { offset: -0.5 }),
  call("anatomia.domains.suggest", { noLlm: "x", only: "y" }), call("anatomia.domains.suggest", { noLlm: 1, only: ["a", 3, null, {}] }),
  call("anatomia.projects.list"), call("anatomia.projects.list", {}), call("anatomia.projects.list", { zz: 1 }), call("anatomia.projects.add", { name: "x" }),
  ...["callers", "callees"].map(name => call("anatomia." + name, { symbol: "a", project: "none" })),
  call("anatomia.impact", { anchor: "a", project: "none" }), call("anatomia.projects.analyze", { project: "none" }), call("anatomia.projects.analyze", {}),
  ...["map.domains", "map.function", "context", "verify", "where", "scenes", "knowledge.status", "knowledge.migration.plan", "projects.analyze"].map(name => call("anatomia." + name)),
];

try {
  const { ProjectManager } = await import("../../../dist/project/manager.js");
  const { ProjectRegistry } = await import("../../../dist/project/registry.js");
  const { createServer } = await import("../../../dist/adapters/mcp.js");
  const input = new PassThrough(), output = new PassThrough();
  let received = "";
  output.on("data", chunk => { received += chunk; });
  const server = createServer(new ProjectManager(new ProjectRegistry(), { homeDir: home }));
  await server.connect(new StdioServerTransport(input, output));
  const rows = [];
  for (const [index, item] of lines.entries()) {
    const line = typeof item === "string" ? item : JSON.stringify(item);
    const answered = () => received.indexOf("\n") + 1;
    received = "";
    // A line without an answer is settled when the ping that follows it has been answered.
    const probe = JSON.stringify({ jsonrpc: "2.0", id: "probe" + index, method: "ping" });
    input.write(line + "\n");
    for (let i = 0; i < 50 && !answered(); ++i) await tick();
    input.write(probe + "\n");
    while (!received.includes(`"id":"probe${index}"`)) await tick();
    const replies = received.split("\n").filter(Boolean);
    assert.equal(JSON.parse(replies.pop()).id, "probe" + index);
    assert.ok(replies.length < 2, line);
    rows.push([line, replies[0] ?? null]);
  }
  const data = "[\n" + rows.map(row => JSON.stringify(row)).join(",\n") + "\n]\n";
  if (check) assert.equal(readFileSync(file, "utf8"), data, "native/tests/golden/10/mcp.json");
  else {
    mkdirSync(dirname(file), { recursive: true });
    writeFileSync(file, data);
  }
} finally {
  rmSync(home, { recursive: true });
}
