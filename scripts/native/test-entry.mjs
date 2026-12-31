// Independent readers. Run with node --test scripts/native/test-entry.mjs.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { readFileSync, readdirSync } from "node:fs";
import { join } from "node:path";
import test from "node:test";
import { inventory, ledgers } from "./entry-inventory.mjs";

const base = "native/tests/golden";
const read = path => {
  const bytes = readFileSync(join(base, path), "utf8");
  assert.ok(bytes.endsWith("\n") && !bytes.includes("\r"));
  assert.ok(!bytes.includes(process.cwd()) && !bytes.includes("anatomia-golden-"), path);
  return JSON.parse(bytes);
};
const sha = value => createHash("sha256").update(value).digest("hex");

test("25 commands with plain, --json and invalid invocations, plus unknown", () => {
  const names = readdirSync(join(base, "cli")).filter(f => f.endsWith(".json") && f !== "unknown.json");
  assert.equal(names.length, 25);
  const unknown = read("cli/unknown.json");
  assert.match(unknown.stderr, /Unknown subcommand "unknown"/);
  assert.equal(unknown.exitCode, 1);
  // code-check has its own argv parser before the legacy grammar.
  const grammar = unknown.stderr.trim().split("Expected: ")[1].split(" | ");
  assert.deepEqual(names.map(f => f.slice(0, -5)).sort(), [...grammar, "code-check"].sort());
  for (const file of names) {
    const name = file.slice(0, -5);
    const cases = read("cli/" + file);
    assert.deepEqual(cases.map(row => row.mode), ["plain", "json", "invalid"]);
    const [plain, json, bad] = cases;
    assert.deepEqual(json.argv, [...plain.argv, "--json"]);
    for (const row of cases) {
      assert.equal(row.argv[0], name);
      assert.equal(typeof row.stdin, "string");
      assert.equal(typeof row.stderr, "string");
      assert.equal(typeof row.stdout, "string");
      assert.equal(row.exitCode, row === bad ? (name === "code-check" ? 2 : 1) : (name === "knowledge" ? 1 : 0));
    }
    assert.ok((bad.stderr || bad.stdout).trim(), name);
    if (name === "web") assert.match(plain.stdout, /127\.0\.0\.1:0[\s\S]+shutting down/);
    else if (name === "export-graph") assert.match(json.stdout, /exported graph/);
    else JSON.parse(json.stdout);
  }
});

test("MCP stdio handshake and every advertised tool return JSON content", () => {
  const { messages, responses } = read("mcp/stdio.json");
  assert.deepEqual(messages.slice(0, 3).map(m => m.request.method),
    ["initialize", "notifications/initialized", "tools/list"]);
  assert.equal(messages[0].response.result.serverInfo.name, "anatomia");
  assert.equal(messages[1].response, undefined);
  const names = messages[2].response.result.tools.map(t => t.name);
  assert.equal(new Set(names).size, 17);
  assert.equal(messages.length, 20);
  const results = new Map();
  for (const { request, response } of messages.slice(3)) {
    assert.equal(request.method, "tools/call");
    assert.equal(request.id, response.id);
    assert.ok(!response.error && !response.result.isError);
    const [block] = response.result.content;
    assert.equal(block.type, "text");
    results.set(request.params.name, JSON.parse(block.text));
  }
  assert.deepEqual([...results.keys()], names);
  const anchor = results.get("anatomia.find").hits[0].anchor;
  assert.equal(results.get("anatomia.map.function").anchor, anchor);
  assert.equal(results.get("anatomia.map.functions").functions[0].anchor, anchor);
  assert.equal(results.get("anatomia.projects.analyze").functions, 16);
  assert.ok(responses.includes("draft") && responses.includes("card"));
});

test("all Hono routes, queued work, static and rendered bytes and mutation auth", async () => {
  const { calls, responses } = read("web/routes.json");
  const keys = new Set(calls.map(row => row.method + " " + row.path));
  assert.equal(keys.size, 93);
  assert.equal(calls.length, 97);
  assert.equal(calls.filter(row => row.response.json !== undefined).length, 89);
  const { domainOrganizationPage } = await import("../../dist/adapters/web/domain-organization-page.js");
  const { sceneKnowledgePage } = await import("../../dist/adapters/web/scene-knowledge-page.js");
  const pages = new Map([
    ["/domain-organization/:id", domainOrganizationPage], ["/scene-knowledge/:id", sceneKnowledgePage],
  ]);
  const rendered = new Set(), assets = new Set();
  for (const { path, url, response: r } of calls) {
    assert.ok(r.status < 500 || (path.endsWith("/source-view/launch") && r.status === 503), path);
    if (path.endsWith("-jobs")) assert.equal(r.json.jobs[0].state, "done");
    if (path.endsWith(".js") || path === "/") {
      const asset = path === "/" ? "index.html" : path.slice(1);
      const bytes = readFileSync(join("src/adapters/web/public", asset));
      assert.equal(r.bytes, bytes.length);
      assert.equal(r.sha256, sha(bytes));
      assets.add(asset);
    } else if (pages.has(path)) {
      const bytes = Buffer.from(pages.get(path)(decodeURIComponent(url.split("/").at(-1))));
      assert.equal(r.status, 200);
      assert.match(r.contentType, /^text\/html/);
      assert.equal(r.bytes, bytes.length);
      assert.equal(r.sha256, sha(bytes));
      rendered.add(path);
    }
  }
  assert.equal(assets.size, 6);
  assert.deepEqual(rendered, new Set(pages.keys()));
  assert.equal(calls.filter(row => row.response.status === 410 && row.path.includes("/adjust/")).length, 5);
  assert.deepEqual(calls.filter(row => row.path === "/api/verify").map(row => row.response.status), [200, 401]);
  assert.deepEqual(calls.filter(row => row.path.endsWith("/map/functions/:domainId")).map(row => row.response.status), [404, 200]);
  for (const key of ["search", "rank", "draft", "card"]) assert.ok(responses.includes(key));
});

test("source inventory agrees with every request and both documentation tables", () => {
  const { env, routes } = inventory();
  assert.equal(routes.size, 93);
  const runtime = [...env.keys()].filter(name => [...env.get(name)].some(path => !path.startsWith("scripts/")));
  assert.equal(runtime.filter(name => !["NODE_ENV", "VITEST"].includes(name)).length, 50);
  assert.equal(env.size, 56);
  for (const key of ["CONCORDIA_TASK_WORKFLOW_URL", "MEMORIA_TASK_URL", "ANATOMIA_BUILTIN_DOMAINS",
    "AUGUR_CONTRACT_LOG_RETENTION_DAYS", "ANATOMIA_AUGUR_DIR"]) assert.ok(env.has(key));
  assert.ok(!env.has("ANATOMIA_ZONE"));
  ledgers(read("web/routes.json").calls);
});

for (const variant of ["registry", "limit"]) {
  test("retune records writes, changes, removals and iteration state: " + variant, () => {
    const part = key => read("02/dev-cli/retune/" + variant + "/" + key + ".json");
    const input = part("input");
    const output = JSON.parse(part("stdout"));
    assert.equal(part("exitCode"), 0);
    assert.deepEqual(input.responses, ["taxonomy", "assignment"]);
    assert.equal(output.haltForHuman, variant === "limit");
    assert.equal(output.iteration, variant === "limit" ? 2 : 1);
    const created = new Map(part("created").map(f => [f.path, f.content]));
    for (const path of output.written) {
      assert.ok(!Object.hasOwn(input.inputs, path));
      assert.ok(created.get(path).length);
    }
    const [change] = part("updated");
    assert.equal(sha(change.before), input.inputs[change.path]);
    if (variant === "registry") {
      assert.equal(JSON.parse(change.after).projects[0].ontologyDir, "<CASE>/market/spec/domains");
    } else {
      assert.match(part("stderr"), /projects\.json ontologyDir update skipped/);
      assert.equal(JSON.parse(change.after).iterations, 2);
    }
    const [removed] = part("deleted");
    assert.equal(removed.path, "spec/domains/market.domain.json");
    assert.equal(sha(removed.content), input.inputs[removed.path]);
  });
}

test("measure covers both root modes, self-analyze collects TypeScript from its copy", () => {
  for (const path of ["measure/defaults", "measure/multiple", "self-analyze/src"]) {
    const part = key => read("02/dev-cli/" + path + "/" + key + ".json");
    const result = JSON.parse(part("stdout"));
    assert.equal(part("exitCode"), 0);
    assert.equal(part("input").argv.length, path === "measure/multiple" ? 2 : 0);
    if (path.startsWith("measure/")) {
      assert.equal(result.coverage.parsed, 3);
      assert.ok(result.specLinking.clauses > 0 && result.bundleDeterminism.identical);
    } else {
      assert.equal(result.fileCollection.tsFilesFound, 3);
      assert.ok(result.hotspots.topComplexByAstNodes.length);
    }
    assert.equal(result.verify.gates.length, 5);
    assert.match(result.verify.suggestion, /warn spec_linkage/);
    assert.ok(part("created").some(row => row.path === "logs/contracts.jsonl"));
    assert.deepEqual(part("updated"), []);
    assert.deepEqual(part("deleted"), []);
  }
});

test("self-analyze preserves the 22 project inputs and records runtime dependencies separately", () => {
  const { inputs, runtime } = read("02/dev-cli/self-analyze/src/input.json");
  const prefix = "  native/tests/fixtures/market/";
  const fixture = readFileSync("native/tests/fixtures/SHA256SUMS", "utf8").split("\n")
    .filter(row => row.includes(prefix)).map(row => row.split(prefix));
  const script = "scripts/self-analyze.mjs";
  const paths = [...fixture.map(([, path]) => path), ".anatomia/entrypoints.json", script];
  assert.equal(paths.length, 22);
  assert.deepEqual(Object.keys(inputs), paths.sort());
  const header = "---\ntype: feature\ntitle: Market\nservice: market\nx-anatomia:\n  kind: specification\n  id: spec:market/checkout\n---\n";
  for (const [hash, path] of fixture) {
    if (path === "spec/feature/market.md") {
      const source = readFileSync(join("native/tests/fixtures/market", path + ".fixture"));
      assert.equal(sha(source), hash);
      assert.equal(inputs[path], sha(Buffer.concat([Buffer.from(header), source])));
    } else assert.equal(inputs[path], hash, path);
  }
  const entrypoints = JSON.stringify({ include: [{ namePattern: "^start$" }] }, null, 2) + "\n";
  assert.equal(inputs[".anatomia/entrypoints.json"], sha(entrypoints));
  assert.equal(inputs[script], sha(readFileSync(script)));
  assert.equal(runtime.lockSha256, sha(readFileSync("package-lock.json")));
  assert.ok(Number.isInteger(runtime.modules) && runtime.modules >= 6);
  assert.match(runtime.modulesSha256, /^[a-f0-9]{64}$/);
});

test("each new generator and test has one owner and an infrastructure layer", async () => {
  const { layerOfPath } = await import("../../dist/domains/program/layer-paths.js");
  const { matchesFilter } = await import("../../dist/domains/predicate.js");
  const config = JSON.parse(readFileSync(".anatomia/layers.json"));
  const domains = readdirSync("spec/domains").filter(file => file.endsWith(".domain.json"))
    .map(file => JSON.parse(readFileSync(join("spec/domains", file))));
  const paths = readdirSync("scripts/native").filter(name => name.endsWith(".mjs"));
  for (const name of paths) {
    const path = "scripts/native/" + name;
    assert.equal(layerOfPath(config, path), "infrastructure");
    const node = { name: "echo", sourceRange: { filePath: join(process.cwd(), path) } };
    const owners = domains.filter(d => d.membership.some(filter => matchesFilter(node, filter, { repoRoot: process.cwd() })));
    assert.deepEqual(owners.map(d => d.name), ["supply-verify"], path);
  }
});
